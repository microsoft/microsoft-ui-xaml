// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreServicesAnimationIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <DisableErrorReportingScopeGuard.h>
#include <ControlHelper.h>
#include <IslandCoreTestHelpers.h>
#include <Microsoft.UI.Xaml.h>
#include <cmath>

#undef GetCurrentTime // windows.h macro; Storyboard::GetCurrentTime is used here.

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace IslandCoreTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    namespace
    {
        using xaml_animation::ClockState;
        using xaml_animation::Storyboard;

        wf::TimeSpan TimeSpanFromSeconds(double seconds)
        {
            wf::TimeSpan span;
            span.Duration = static_cast<INT64>(seconds * 10000000.0);
            return span;
        }

        xaml::Duration DurationFromSeconds(double seconds)
        {
            return xaml::DurationHelper::FromTimeSpan(TimeSpanFromSeconds(seconds));
        }

        xaml_animation::DoubleAnimation^ MakeDoubleAnimation(double to)
        {
            auto animation = ref new xaml_animation::DoubleAnimation();
            animation->To = to;
            animation->Duration = DurationFromSeconds(0);
            return animation;
        }

        xaml_animation::ColorAnimation^ MakeColorAnimation(::Windows::UI::Color to)
        {
            auto animation = ref new xaml_animation::ColorAnimation();
            animation->To = to;
            animation->Duration = DurationFromSeconds(0);
            return animation;
        }

        void AppendAnimation(Storyboard^ storyboard, xaml_animation::Timeline^ animation, xaml::DependencyObject^ target, Platform::String^ path)
        {
            Storyboard::SetTarget(animation, target);
            Storyboard::SetTargetProperty(animation, path);
            storyboard->Children->Append(animation);
        }

        void AppendPaddingKeyFrame(xaml_animation::ObjectAnimationUsingKeyFrames^ animation, double seconds, double padding)
        {
            auto keyFrame = ref new xaml_animation::DiscreteObjectKeyFrame();
            keyFrame->KeyTime = xaml_animation::KeyTimeHelper::FromTimeSpan(TimeSpanFromSeconds(seconds));
            keyFrame->Value = xaml::Thickness{ padding, padding, padding, padding };
            animation->KeyFrames->Append(keyFrame);
        }

        // Must run on the UI thread. The event is set for each unhandled error, and the app goes on.
        wf::EventRegistrationToken HandleUnhandledErrors(const std::shared_ptr<Event>& error)
        {
            return xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
                [error](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
                {
                    LOG_OUTPUT(L"UnhandledException 0x%08x", args->Exception.Value);
                    args->Handled = true;
                    error->Set();
                });
        }

        struct BeginResult
        {
            HRESULT hr = E_PENDING;
            ClockState state = ClockState::Active;
            std::wstring message; // Only set by TryBeginReadingError.
        };

        // Must run on the UI thread. Begins a new one-animation storyboard and reports the Begin HRESULT and the state
        // right after it. The storyboard is released when the caller's UI-thread callback returns.
        BeginResult TryBegin(xaml_animation::Timeline^ animation, xaml::DependencyObject^ target, Platform::String^ path)
        {
            BeginResult result;
            auto storyboard = ref new Storyboard();
            Storyboard::SetTarget(animation, target);
            Storyboard::SetTargetProperty(animation, path);
            storyboard->Children->Append(animation);
            try
            {
                storyboard->Begin();
                result.hr = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                result.hr = e->HResult;
            }
            result.state = storyboard->GetCurrentState();
            return result;
        }

        // Like TryBegin, but calls Begin through the ABI so the error XAML originated stays on the thread (a C++/CX
        // exception consumes it) and returns its message.
        BeginResult TryBeginReadingError(xaml_animation::Timeline^ animation, xaml::DependencyObject^ target, Platform::String^ path)
        {
            BeginResult result;
            auto storyboard = ref new Storyboard();
            Storyboard::SetTarget(animation, target);
            Storyboard::SetTargetProperty(animation, path);
            storyboard->Children->Append(animation);
            wrl::ComPtr<ABI::Microsoft::UI::Xaml::Media::Animation::IStoryboard> abiStoryboard;
            result.hr = reinterpret_cast<IInspectable*>(storyboard)->QueryInterface(IID_PPV_ARGS(&abiStoryboard));
            if (SUCCEEDED(result.hr))
            {
                wrl::ComPtr<IRestrictedErrorInfo> errorInfo;
                std::ignore = ::GetRestrictedErrorInfo(&errorInfo); // Drain an earlier error.
                errorInfo.Reset();
                result.hr = abiStoryboard->Begin();
                if (SUCCEEDED(::GetRestrictedErrorInfo(&errorInfo)) && errorInfo)
                {
                    wil::unique_bstr description, restrictedDescription, capabilitySid;
                    HRESULT error = S_OK;
                    if (SUCCEEDED(errorInfo->GetErrorDetails(&description, &error, &restrictedDescription, &capabilitySid)) && restrictedDescription)
                    {
                        result.message = restrictedDescription.get();
                    }
                }
            }
            result.state = storyboard->GetCurrentState();
            return result;
        }

        void VerifyBeginFailed(const BeginResult& result, const wchar_t* path)
        {
            LOG_OUTPUT(L"'%s': Begin hr=0x%08x, state=%d", path, result.hr, static_cast<int>(result.state));
            VERIFY_IS_TRUE(FAILED(result.hr) && result.hr != E_PENDING);
            VERIFY_ARE_EQUAL(ClockState::Stopped, result.state);
        }

        struct StoryboardSnapshot
        {
            ClockState state = ClockState::Stopped;
            INT64 time = -1;
            double opacity = -1;
        };

        StoryboardSnapshot ReadStoryboard(Storyboard^ storyboard, xaml::UIElement^ target)
        {
            StoryboardSnapshot snapshot;
            RunOnUIThread([&]()
            {
                snapshot.state = storyboard->GetCurrentState();
                snapshot.time = storyboard->GetCurrentTime().Duration;
                snapshot.opacity = target->Opacity;
            });
            return snapshot;
        }

        // Ticks until the storyboard time is past 'after'. Returns the last snapshot.
        StoryboardSnapshot TickUntilTimePasses(Storyboard^ storyboard, xaml::UIElement^ target, INT64 after)
        {
            StoryboardSnapshot snapshot = ReadStoryboard(storyboard, target);
            for (int i = 0; i < 50 && snapshot.time <= after; i++)
            {
                TestServices::WindowHelper->SynchronouslyTickUIThread(1);
                snapshot = ReadStoryboard(storyboard, target);
            }
            return snapshot;
        }
    }

    bool CoreServicesAnimationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CoreServicesAnimationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CoreServicesAnimationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CoreServicesAnimationIntegrationTests::MalformedTargetPropertyPathsFailBegin()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        xaml_shapes::Rectangle^ rect = nullptr;
        xaml_controls::StackPanel^ panel = nullptr;
        xaml_controls::Border^ border = nullptr;
        xaml_controls::TextBlock^ text = nullptr;
        xaml::UIElement^ firstPanelChild = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]() { rect = nullptr; panel = nullptr; border = nullptr; text = nullptr; firstPanelChild = nullptr; });

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Canvas();
            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 40;
            rect->Height = 30;
            rect->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            xaml_controls::Canvas::SetLeft(rect, 10);
            panel = ref new xaml_controls::StackPanel();
            for (int i = 0; i < 2; i++)
            {
                auto child = ref new xaml_controls::Border();
                child->Width = 10;
                child->Height = 10;
                panel->Children->Append(child);
            }
            xaml_controls::Canvas::SetTop(panel, 40);
            border = ref new xaml_controls::Border();
            text = ref new xaml_controls::TextBlock();
            text->Text = L"7";
            border->Child = text;
            xaml_controls::Canvas::SetTop(border, 80);
            root->Children->Append(rect);
            root->Children->Append(panel);
            root->Children->Append(border);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        RunOnUIThread([&]() { firstPanelChild = panel->Children->GetAt(0); });

        enum class Target { Rect, Panel, Border };
        struct BadPath { Target target; const wchar_t* path; };
        const BadPath badPaths[] = {
            { Target::Rect, L"(Canvas.Left" },                              // missing ')'
            { Target::Panel, L"(Panel.Children)[-1].(UIElement.Opacity)" }, // negative index
            { Target::Panel, L"(Panel.Children)[0" },                       // missing ']'
            { Target::Panel, L"(Panel.Children)[0}.(UIElement.Opacity)" },  // wrong closing bracket
            { Target::Border, L"(Border.Child)x(UIElement.Opacity)" },      // non-'.' separator between steps
            { Target::Border, L"(Border.Child)[0].(UIElement.Opacity)" },   // indexer on a non-collection value
            { Target::Rect, L"(UIElement.Opacity)x" },                      // trailing characters
            { Target::Border, L"(Border.Bogus)" },                          // unknown property
            { Target::Rect, L"(Canvas.foo:Left)" },                         // namespace-prefixed property name
        };

        auto targetOf = [&](Target target) -> xaml::DependencyObject^
        {
            return (target == Target::Rect) ? static_cast<xaml::DependencyObject^>(rect)
                : (target == Target::Panel) ? static_cast<xaml::DependencyObject^>(panel) : static_cast<xaml::DependencyObject^>(border);
        };

        for (const auto& bad : badPaths)
        {
            BeginResult result;
            RunOnUIThread([&]()
            {
                result = TryBegin(MakeDoubleAnimation(0.25), targetOf(bad.target), ref new Platform::String(bad.path));
            });
            VerifyBeginFailed(result, bad.path);
        }

        LOG_OUTPUT(L"> An unknown property is diagnosed differently from a known property of an incompatible type.");
        // Language-neutral: each originated message names its own input (the whole unknown path, or the property name of the
        // wrong-typed one); with that replaced by a placeholder both unknown paths give the same diagnosis and the wrong type differs.
        struct Diagnosed { Target target; const wchar_t* path; const wchar_t* named; };
        const Diagnosed diagnosed[] = {
            { Target::Border, L"(Border.Bogus)", L"(Border.Bogus)" },
            { Target::Rect, L"(Canvas.foo:Left)", L"(Canvas.foo:Left)" },
            { Target::Border, L"(Border.Background)", L"Background" }, // Brush property, DoubleAnimation
        };
        std::wstring diagnoses[ARRAYSIZE(diagnosed)];
        for (size_t i = 0; i < ARRAYSIZE(diagnosed); i++)
        {
            const auto& entry = diagnosed[i];
            BeginResult result;
            RunOnUIThread([&]()
            {
                result = TryBeginReadingError(MakeDoubleAnimation(0.25), targetOf(entry.target), ref new Platform::String(entry.path));
            });
            VerifyBeginFailed(result, entry.path);
            LOG_OUTPUT(L"  message: '%s'", result.message.c_str());
            const size_t found = result.message.find(entry.named);
            VERIFY_IS_TRUE(found != std::wstring::npos);
            diagnoses[i] = result.message;
            if (found != std::wstring::npos)
            {
                diagnoses[i].replace(found, wcslen(entry.named), L"{}");
            }
        }
        VERIFY_IS_TRUE(diagnoses[0] == diagnoses[1]);
        VERIFY_IS_TRUE(diagnoses[0] != diagnoses[2]);
        wh->WaitForIdle();

        LOG_OUTPUT(L"> Nothing the failed storyboards targeted changed.");
        double rectOpacity = 0, rectLeft = 0, textOpacity = 0;
        unsigned int childCount = 0;
        double childOpacity[2] = {};
        bool sameChild = false, sameFirstPanelChild = false, noBorderBackground = false;
        RunOnUIThread([&]()
        {
            rectOpacity = rect->Opacity;
            rectLeft = xaml_controls::Canvas::GetLeft(rect);
            textOpacity = text->Opacity;
            childCount = panel->Children->Size;
            for (unsigned int i = 0; i < 2 && i < childCount; i++)
            {
                childOpacity[i] = panel->Children->GetAt(i)->Opacity;
            }
            sameChild = ControlHelper::AreSameObject(border->Child, text);
            noBorderBackground = border->Background == nullptr;
            sameFirstPanelChild = childCount > 0 && ControlHelper::AreSameObject(panel->Children->GetAt(0), firstPanelChild);
        });
        VERIFY_ARE_EQUAL(1.0, rectOpacity);
        VERIFY_ARE_EQUAL(10.0, rectLeft);
        VERIFY_ARE_EQUAL(1.0, textOpacity);
        VERIFY_ARE_EQUAL(2u, childCount);
        VERIFY_ARE_EQUAL(1.0, childOpacity[0]);
        VERIFY_ARE_EQUAL(1.0, childOpacity[1]);
        VERIFY_IS_TRUE(sameChild);
        VERIFY_IS_TRUE(sameFirstPanelChild);
        VERIFY_IS_TRUE(noBorderBackground);

        LOG_OUTPUT(L"> The well-formed versions of the same paths animate.");
        BeginResult good[4];
        RunOnUIThread([&]()
        {
            good[0] = TryBegin(MakeDoubleAnimation(33), rect, L"(Canvas.Left)");
            good[1] = TryBegin(MakeDoubleAnimation(0.25), rect, L"(UIElement.Opacity)");
            good[2] = TryBegin(MakeDoubleAnimation(0.5), panel, L"(Panel.Children)[1].(UIElement.Opacity)");
            good[3] = TryBegin(MakeDoubleAnimation(0.75), border, L"(Border.Child).(UIElement.Opacity)");
        });
        for (const auto& result : good)
        {
            VERIFY_ARE_EQUAL(S_OK, result.hr);
        }
        wh->WaitForIdle();
        RunOnUIThread([&]()
        {
            rectLeft = xaml_controls::Canvas::GetLeft(rect);
            rectOpacity = rect->Opacity;
            childOpacity[0] = panel->Children->GetAt(0)->Opacity;
            childOpacity[1] = panel->Children->GetAt(1)->Opacity;
            textOpacity = text->Opacity;
        });
        VERIFY_ARE_EQUAL(33.0, rectLeft);
        VERIFY_IS_LESS_THAN(std::fabs(rectOpacity - 0.25), 0.001);
        VERIFY_ARE_EQUAL(1.0, childOpacity[0]);
        VERIFY_IS_LESS_THAN(std::fabs(childOpacity[1] - 0.5), 0.001);
        VERIFY_IS_LESS_THAN(std::fabs(textOpacity - 0.75), 0.001);
    }

    void CoreServicesAnimationIntegrationTests::NullIntermediatePathValuesFailBegin()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        xaml_controls::Border^ outer = nullptr;
        xaml_controls::Border^ inner = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]() { outer = nullptr; inner = nullptr; });

        RunOnUIThread([&]()
        {
            inner = ref new xaml_controls::Border();
            inner->Width = 20;
            inner->Height = 20;
            outer = ref new xaml_controls::Border();
            outer->Padding = xaml::Thickness{ 5, 5, 5, 5 };
            outer->Child = inner;
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(outer);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        bool preconditionsNull = false;
        RunOnUIThread([&]() { preconditionsNull = outer->Background == nullptr && inner->Background == nullptr && inner->Projection == nullptr; });
        VERIFY_IS_TRUE(preconditionsNull);

        const wchar_t* firstNull = L"(Border.Background).(SolidColorBrush.Color)";
        const wchar_t* laterNull = L"(Border.Child).(Border.Background).(SolidColorBrush.Color)";
        const wchar_t* indexedNull = L"(Border.Child).(UIElement.Projection)[0]";
        BeginResult failed[3];
        RunOnUIThread([&]()
        {
            failed[0] = TryBegin(MakeColorAnimation(Microsoft::UI::Colors::Blue), outer, ref new Platform::String(firstNull));
            failed[1] = TryBegin(MakeColorAnimation(Microsoft::UI::Colors::Blue), outer, ref new Platform::String(laterNull));
            failed[2] = TryBegin(MakeDoubleAnimation(5), outer, ref new Platform::String(indexedNull));
        });
        VerifyBeginFailed(failed[0], firstNull);
        VerifyBeginFailed(failed[1], laterNull);
        VerifyBeginFailed(failed[2], indexedNull);
        wh->WaitForIdle();

        LOG_OUTPUT(L"> The missing brushes and projection were not created.");
        bool stillNull = false;
        RunOnUIThread([&]() { stillNull = outer->Background == nullptr && inner->Background == nullptr && inner->Projection == nullptr; });
        VERIFY_IS_TRUE(stillNull);

        LOG_OUTPUT(L"> Once the app supplies the brushes, the same paths animate them.");
        BeginResult succeeded[2];
        RunOnUIThread([&]()
        {
            outer->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            inner->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            succeeded[0] = TryBegin(MakeColorAnimation(Microsoft::UI::Colors::Blue), outer, ref new Platform::String(firstNull));
            succeeded[1] = TryBegin(MakeColorAnimation(Microsoft::UI::Colors::Lime), outer, ref new Platform::String(laterNull));
        });
        VERIFY_ARE_EQUAL(S_OK, succeeded[0].hr);
        VERIFY_ARE_EQUAL(S_OK, succeeded[1].hr);
        wh->WaitForIdle();

        // Read the brushes back from the elements: animating a brush through its owner may substitute a copy.
        ::Windows::UI::Color outerColor = {}, innerColor = {};
        bool readBrushes = false;
        RunOnUIThread([&]()
        {
            auto outerBrush = dynamic_cast<xaml_media::SolidColorBrush^>(outer->Background);
            auto innerBrush = dynamic_cast<xaml_media::SolidColorBrush^>(inner->Background);
            readBrushes = outerBrush != nullptr && innerBrush != nullptr;
            if (readBrushes)
            {
                outerColor = outerBrush->Color;
                innerColor = innerBrush->Color;
            }
        });
        VERIFY_IS_TRUE(readBrushes);
        VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Blue, outerColor);
        VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Lime, innerColor);
    }

    void CoreServicesAnimationIntegrationTests::PausedStoryboardIsInactiveWhilePublicStateStaysActive()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        auto completed = std::make_shared<Event>();
        xaml_shapes::Rectangle^ rect = nullptr;
        Storyboard^ storyboard = nullptr;

        // Runs before the cleanup wrapper's idle wait, which would wait for a running animation.
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (storyboard)
                    {
                        storyboard->Stop();
                    }
                    storyboard = nullptr;
                    rect = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: stopping the storyboard failed.");
            }
        });

        RunOnUIThread([&]()
        {
            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 50;
            rect->Height = 50;
            rect->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(rect);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto animation = ref new xaml_animation::DoubleAnimation();
            animation->From = 1.0;
            animation->To = 0.0;
            animation->Duration = DurationFromSeconds(3);
            animation->FillBehavior = xaml_animation::FillBehavior::HoldEnd;
            Storyboard::SetTarget(animation, rect);
            Storyboard::SetTargetProperty(animation, L"(UIElement.Opacity)");
            storyboard = ref new Storyboard();
            storyboard->Children->Append(animation);
            storyboard->Completed += ref new wf::EventHandler<Platform::Object^>([completed](Platform::Object^, Platform::Object^)
            {
                completed->Set();
            });
            storyboard->Begin();
        });

        LOG_OUTPUT(L"> Running");
        auto running = TickUntilTimePasses(storyboard, rect, 0);
        VERIFY_IS_GREATER_THAN(running.time, 0LL);
        VERIFY_ARE_EQUAL(ClockState::Active, running.state);
        VERIFY_IS_TRUE(wh->IsStoryboardActive(storyboard));

        LOG_OUTPUT(L"> Paused: still Active publicly, but the clock is frozen and the hook reports it inactive.");
        RunOnUIThread([&]() { storyboard->Pause(); });
        wh->SynchronouslyTickUIThread(1);
        auto paused = ReadStoryboard(storyboard, rect);
        ::Sleep(300);
        wh->SynchronouslyTickUIThread(2);
        auto pausedLater = ReadStoryboard(storyboard, rect);
        LOG_OUTPUT(L"paused time %lld -> %lld", paused.time, pausedLater.time);
        VERIFY_ARE_EQUAL(paused.time, pausedLater.time);
        VERIFY_ARE_EQUAL(ClockState::Active, pausedLater.state);
        VERIFY_IS_FALSE(wh->IsStoryboardActive(storyboard));
        VERIFY_IS_FALSE(completed->HasFired());

        LOG_OUTPUT(L"> Resumed: time advances again and the hook reports it active.");
        RunOnUIThread([&]() { storyboard->Resume(); });
        auto resumed = TickUntilTimePasses(storyboard, rect, pausedLater.time);
        VERIFY_IS_GREATER_THAN(resumed.time, pausedLater.time);
        VERIFY_ARE_EQUAL(ClockState::Active, resumed.state);
        VERIFY_IS_TRUE(wh->IsStoryboardActive(storyboard));

        LOG_OUTPUT(L"> Completed with HoldEnd: Filling and inactive.");
        completed->WaitFor(std::chrono::seconds(15));
        auto filling = ReadStoryboard(storyboard, rect);
        VERIFY_ARE_EQUAL(ClockState::Filling, filling.state);
        VERIFY_ARE_EQUAL(0.0, filling.opacity);
        VERIFY_IS_FALSE(wh->IsStoryboardActive(storyboard));

        LOG_OUTPUT(L"> Stopped: Stopped, base value restored, inactive.");
        RunOnUIThread([&]() { storyboard->Stop(); });
        wh->WaitForIdle();
        auto stopped = ReadStoryboard(storyboard, rect);
        VERIFY_ARE_EQUAL(ClockState::Stopped, stopped.state);
        VERIFY_ARE_EQUAL(1.0, stopped.opacity);
        VERIFY_IS_FALSE(wh->IsStoryboardActive(storyboard));
    }

    void CoreServicesAnimationIntegrationTests::ParenthesizedOwnPropertyPathAnimatesCustomControlProperty()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        // ProgressRing is a library (custom) control: its Value property is not a built-in XAML property.
        xaml_controls::ProgressRing^ ring = nullptr;
        Storyboard^ parenthesized = nullptr;
        Storyboard^ plain = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            for (auto storyboard : { parenthesized, plain })
            {
                if (storyboard)
                {
                    storyboard->Stop();
                }
            }
            parenthesized = nullptr;
            plain = nullptr;
            ring = nullptr;
        });
        RunOnUIThread([&]()
        {
            ring = ref new xaml_controls::ProgressRing();
            ring->IsIndeterminate = false;
            ring->Minimum = 0;
            ring->Maximum = 100;
            ring->Value = 5;
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(ring);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        const auto makeStoryboard = [&](double to, Platform::String^ path)
        {
            auto animation = MakeDoubleAnimation(to);
            animation->EnableDependentAnimation = true;
            auto storyboard = ref new Storyboard();
            Storyboard::SetTarget(animation, ring);
            Storyboard::SetTargetProperty(animation, path);
            storyboard->Children->Append(animation);
            return storyboard;
        };
        const auto readValue = [&]()
        {
            double value = -1;
            RunOnUIThread([&]() { value = ring->Value; });
            return value;
        };

        LOG_OUTPUT(L"> '(Value)' names the target's own property.");
        HRESULT parenthesizedBegin = E_PENDING;
        RunOnUIThread([&]()
        {
            parenthesized = makeStoryboard(42, L"(Value)");
            parenthesizedBegin = CaptureHResult([&]() { parenthesized->Begin(); });
        });
        wh->SynchronouslyTickUIThread(2);
        const double parenthesizedValue = readValue();
        RunOnUIThread([&]() { parenthesized->Stop(); });
        wh->SynchronouslyTickUIThread(2);
        const double afterStop = readValue();

        LOG_OUTPUT(L"> 'Value' names it too.");
        HRESULT plainBegin = E_PENDING;
        RunOnUIThread([&]()
        {
            plain = makeStoryboard(17, L"Value");
            plainBegin = CaptureHResult([&]() { plain->Begin(); });
        });
        wh->SynchronouslyTickUIThread(2);
        const double plainValue = readValue();
        RunOnUIThread([&]() { plain->Stop(); });

        LOG_OUTPUT(L"> Control: an unknown parenthesized name fails.");
        BeginResult unknown;
        RunOnUIThread([&]()
        {
            auto animation = MakeDoubleAnimation(1);
            animation->EnableDependentAnimation = true;
            unknown = TryBegin(animation, ring, L"(Bogus)");
        });
        wh->WaitForIdle();
        const double finalValue = readValue();

        LOG_OUTPUT(L"Values: '(Value)' %f, after Stop %f, 'Value' %f, final %f", parenthesizedValue, afterStop, plainValue, finalValue);
        VERIFY_SUCCEEDED(parenthesizedBegin);
        VERIFY_ARE_EQUAL(42.0, parenthesizedValue, L"'(Value)' animates the ProgressRing's Value.");
        VERIFY_ARE_EQUAL(5.0, afterStop, L"Stop restores the base value.");
        VERIFY_SUCCEEDED(plainBegin);
        VERIFY_ARE_EQUAL(17.0, plainValue, L"'Value' animates the ProgressRing's Value.");
        VerifyBeginFailed(unknown, L"(Bogus)");
        VERIFY_ARE_EQUAL(5.0, finalValue);
    }

    void CoreServicesAnimationIntegrationTests::WindowIsDrawnAgainAfterHandledAnimationError()
    {
        // No TestCleanupWrapper: it would wait for minutes if the window is not drawn any more.
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        auto error = std::make_shared<Event>();
        auto completed = std::make_shared<Event>();
        auto otherResized = std::make_shared<Event>();
        xaml_controls::Border^ border = nullptr;
        xaml_controls::Border^ other = nullptr;
        xaml_controls::ProgressRing^ ring = nullptr;
        Storyboard^ storyboard = nullptr;
        wf::EventRegistrationToken unhandledToken = {};
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            xaml::Application::Current->UnhandledException -= unhandledToken;
            if (storyboard)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            border = nullptr;
            other = nullptr;
            ring = nullptr;
        });

        RunOnUIThread([&]()
        {
            unhandledToken = HandleUnhandledErrors(error);

            border = ref new xaml_controls::Border();
            border->Height = 20;
            other = ref new xaml_controls::Border();
            other->Height = 20;
            // Value is not a built-in XAML property. An animation sets such a property later in the frame.
            ring = ref new xaml_controls::ProgressRing();
            ring->IsIndeterminate = false;
            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(border);
            root->Children->Append(other);
            root->Children->Append(ring);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        const auto addDoubleAnimation = [&](xaml::DependencyObject^ target, Platform::String^ path, double to, double seconds)
        {
            auto animation = MakeDoubleAnimation(to);
            animation->Duration = DurationFromSeconds(seconds);
            animation->EnableDependentAnimation = true;
            Storyboard::SetTarget(animation, target);
            Storyboard::SetTargetProperty(animation, path);
            storyboard->Children->Append(animation);
        };

        LOG_OUTPUT(L"> A key frame has a value that the property refuses.");
        RunOnUIThread([&]()
        {
            wf::TimeSpan keyTime;
            keyTime.Duration = 1000000; // 0.1 seconds
            auto refused = ref new xaml_animation::DiscreteObjectKeyFrame();
            refused->KeyTime = xaml_animation::KeyTimeHelper::FromTimeSpan(keyTime);
            refused->Value = xaml::Thickness{ -1, -1, -1, -1 };
            auto padding = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            padding->KeyFrames->Append(refused);
            Storyboard::SetTarget(padding, border);
            Storyboard::SetTargetProperty(padding, L"Padding");

            storyboard = ref new Storyboard();
            storyboard->Children->Append(padding);
            addDoubleAnimation(border, L"Height", 40, 0.5);
            storyboard->Completed += ref new wf::EventHandler<Platform::Object^>([completed](Platform::Object^, Platform::Object^)
            {
                completed->Set();
            });
            storyboard->Begin();
        });
        error->WaitForDefault();

        RunOnUIThread([&]()
        {
            other->SizeChanged += ref new xaml::SizeChangedEventHandler([otherResized](Platform::Object^, xaml::SizeChangedEventArgs^)
            {
                otherResized->Set();
            });
            other->Height = 60;
        });
        VERIFY_IS_TRUE(otherResized->WaitForNoThrow(), L"The window is still drawn after the refused value.");
        completed->WaitForDefault();
        wh->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(60.0, other->ActualHeight);
            VERIFY_ARE_EQUAL(40.0, border->ActualHeight);
            VERIFY_ARE_EQUAL(0.0, border->Padding.Top, L"The refused animation is stopped.");
        });
        VERIFY_ARE_EQUAL(1, error->TimesFired());

        LOG_OUTPUT(L"> A property changed callback of the app throws on every tick of a repeating custom-property animation.");
        error->Reset();
        otherResized->Reset();
        RunOnUIThread([&]()
        {
            ring->RegisterPropertyChangedCallback(xaml_controls::ProgressRing::ValueProperty, ref new xaml::DependencyPropertyChangedCallback(
                [](xaml::DependencyObject^, xaml::DependencyProperty^)
                {
                    throw ref new Platform::FailureException();
                }));

            storyboard->Stop();
            storyboard = ref new Storyboard();
            auto repeatingRingAnim = MakeDoubleAnimation(90.0);
            repeatingRingAnim->From = 10.0;
            repeatingRingAnim->Duration = DurationFromSeconds(5.0);
            repeatingRingAnim->RepeatBehavior = xaml_animation::RepeatBehaviorHelper::Forever;
            repeatingRingAnim->EnableDependentAnimation = true;
            Storyboard::SetTarget(repeatingRingAnim, ring);
            Storyboard::SetTargetProperty(repeatingRingAnim, L"(Value)");
            storyboard->Children->Append(repeatingRingAnim);

            addDoubleAnimation(other, L"Height", 80, 0);
            storyboard->Begin();
        });
        error->WaitForDefault();
        VERIFY_IS_TRUE(otherResized->WaitForNoThrow(), L"The window is still drawn after the error in the callback.");

        auto borderResized = std::make_shared<Event>();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(80.0, other->ActualHeight);
            border->SizeChanged += ref new xaml::SizeChangedEventHandler([borderResized](Platform::Object^, xaml::SizeChangedEventArgs^)
            {
                borderResized->Set();
            });
            border->Height = 90;
        });
        VERIFY_IS_TRUE(borderResized->WaitForNoThrow(), L"Subsequent frames keep drawing and the failing custom-property animation stays stopped.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(90.0, border->ActualHeight);
            storyboard->Stop();
            wh->WindowContent = nullptr;
        });
        wh->WaitForIdle();
        VERIFY_ARE_EQUAL(1, error->TimesFired());
    }

    void CoreServicesAnimationIntegrationTests::RefusedValueKeepsLastValuesOfOtherAnimations()
    {
        // No TestCleanupWrapper: it would wait for minutes if the window is not drawn any more.
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        auto error = std::make_shared<Event>();
        auto resized = std::make_shared<Event>();
        xaml_controls::Border^ border = nullptr;
        xaml_controls::ProgressRing^ ring = nullptr;
        Storyboard^ refused = nullptr;
        Storyboard^ other = nullptr;
        wf::EventRegistrationToken unhandledToken = {};
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            xaml::Application::Current->UnhandledException -= unhandledToken;
            for (auto storyboard : { refused, other })
            {
                if (storyboard)
                {
                    storyboard->Stop();
                }
            }
            refused = nullptr;
            other = nullptr;
            border = nullptr;
            ring = nullptr;
        });

        RunOnUIThread([&]()
        {
            unhandledToken = HandleUnhandledErrors(error);
            border = ref new xaml_controls::Border();
            border->Height = 20;
            // Value is not a built-in XAML property. An animation sets such a property after all animations have ticked.
            ring = ref new xaml_controls::ProgressRing();
            ring->IsIndeterminate = false;
            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(border);
            root->Children->Append(ring);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        LOG_OUTPUT(L"> An animation of another storyboard ends in the same frame.");
        RunOnUIThread([&]()
        {
            refused = ref new Storyboard();
            auto padding = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            AppendPaddingKeyFrame(padding, 0, -1);
            AppendAnimation(refused, padding, border, L"Padding");
            other = ref new Storyboard();
            auto value = MakeDoubleAnimation(42);
            value->EnableDependentAnimation = true;
            AppendAnimation(other, value, ring, L"(Value)");

            // The storyboard that begins last ticks first, so its value is waiting when the other one fails.
            refused->Begin();
            other->Begin();
        });
        error->WaitForDefault();
        wh->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(42.0, ring->Value, L"The other animation has set its last value.");
            VERIFY_ARE_EQUAL(0.0, border->Padding.Top);
            refused->Stop();
        });
        VERIFY_ARE_EQUAL(1, error->TimesFired());

        LOG_OUTPUT(L"> A later animation of the same nested storyboard ends in the same frame.");
        error->Reset();
        RunOnUIThread([&]()
        {
            border->SizeChanged += ref new xaml::SizeChangedEventHandler([resized](Platform::Object^, xaml::SizeChangedEventArgs^)
            {
                resized->Set();
            });

            auto nested = ref new Storyboard();
            auto padding = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            AppendPaddingKeyFrame(padding, 0, -1);
            AppendAnimation(nested, padding, border, L"Padding");
            auto height = MakeDoubleAnimation(40);
            height->EnableDependentAnimation = true;
            AppendAnimation(nested, height, border, L"Height");

            // The outer storyboard goes on after the nested one has ended.
            refused = ref new Storyboard();
            refused->Duration = xaml::DurationHelper::Forever;
            refused->Children->Append(nested);
            refused->Begin();
        });
        error->WaitForDefault();
        VERIFY_IS_TRUE(resized->WaitForNoThrow(), L"The later animation has set its last value.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(40.0, border->ActualHeight);
            VERIFY_ARE_EQUAL(0.0, border->Padding.Top);
        });
        VERIFY_ARE_EQUAL(1, error->TimesFired());

        LOG_OUTPUT(L"> Beginning a valid storyboard inside UnhandledException does not flush a failed frame's throwing callback.");
        error->Reset();
        bool startedThird = false;
        bool thirdBeginSucceeded = false;
        bool ringCallbackThrew = false;
        Storyboard^ third = nullptr;
        int64 ringCallbackToken = 0;
        wf::EventRegistrationToken thirdUnhandledToken = {};
        auto cleanupThird = ReleaseOnUIThreadNoThrow([&]()
        {
            if (thirdUnhandledToken.Value != 0)
            {
                xaml::Application::Current->UnhandledException -= thirdUnhandledToken;
            }
            if (ring && ringCallbackToken != 0)
            {
                ring->UnregisterPropertyChangedCallback(xaml_controls::ProgressRing::ValueProperty, ringCallbackToken);
            }
            if (third)
            {
                third->Stop();
                third = nullptr;
            }
        });

        RunOnUIThread([&]()
        {
            if (refused) { refused->Stop(); }
            if (other) { other->Stop(); }
            xaml::Application::Current->UnhandledException -= unhandledToken;
            unhandledToken = {};

            third = ref new Storyboard();
            auto heightAnim = MakeDoubleAnimation(55);
            heightAnim->EnableDependentAnimation = true;
            AppendAnimation(third, heightAnim, border, L"Height");

            thirdUnhandledToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
                [&, error](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
                {
                    args->Handled = true;
                    if (!startedThird)
                    {
                        startedThird = true;
                        try
                        {
                            third->Begin();
                            thirdBeginSucceeded = true;
                        }
                        catch (Platform::Exception^)
                        {
                            thirdBeginSucceeded = false;
                        }
                    }
                    error->Set();
                });

            ringCallbackToken = ring->RegisterPropertyChangedCallback(
                xaml_controls::ProgressRing::ValueProperty,
                ref new xaml::DependencyPropertyChangedCallback([&](xaml::DependencyObject^, xaml::DependencyProperty^)
                {
                    if (ring->Value == 63.0 && !ringCallbackThrew)
                    {
                        ringCallbackThrew = true;
                        throw ref new Platform::FailureException(L"Throwing callback on pending ring write");
                    }
                }));

            refused = ref new Storyboard();
            auto padding = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            AppendPaddingKeyFrame(padding, 0, -1);
            AppendAnimation(refused, padding, border, L"Padding");

            other = ref new Storyboard();
            auto value = MakeDoubleAnimation(63);
            value->EnableDependentAnimation = true;
            AppendAnimation(other, value, ring, L"(Value)");

            refused->Begin();
            other->Begin();
        });
        error->WaitForDefault();
        wh->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(thirdBeginSucceeded, L"Storyboard.Begin inside UnhandledException must not throw from the failed frame's pending write.");
            VERIFY_IS_TRUE(ringCallbackThrew, L"The failed frame's pending write must still be delivered on the recovery frame.");
            VERIFY_ARE_EQUAL(63.0, ring->Value, L"Pending ring value must still be applied.");
            VERIFY_ARE_EQUAL(55.0, border->ActualHeight, L"The third storyboard started in UnhandledException must finish.");
        });

        // Stopping a custom-property animation inside UnhandledException must supersede any pending
        // write left over from the failed frame instead of letting the recovery frame restore it.
        bool stoppedInHandler = false;
        error->Reset();
        RunOnUIThread([&]()
        {
            if (refused) { refused->Stop(); }
            if (other) { other->Stop(); }
            if (third) { third->Stop(); }
            if (thirdUnhandledToken.Value != 0)
            {
                xaml::Application::Current->UnhandledException -= thirdUnhandledToken;
                thirdUnhandledToken = {};
            }
            if (ringCallbackToken != 0)
            {
                ring->UnregisterPropertyChangedCallback(xaml_controls::ProgressRing::ValueProperty, ringCallbackToken);
                ringCallbackToken = 0;
            }
            ring->Value = 12.0;

            thirdUnhandledToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
                [&, error](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
                {
                    args->Handled = true;
                    if (!stoppedInHandler)
                    {
                        stoppedInHandler = true;
                        other->Stop();
                    }
                    error->Set();
                });

            refused = ref new Storyboard();
            auto padding = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            AppendPaddingKeyFrame(padding, 0, -1);
            AppendAnimation(refused, padding, border, L"Padding");

            other = ref new Storyboard();
            auto value = MakeDoubleAnimation(77);
            value->EnableDependentAnimation = true;
            AppendAnimation(other, value, ring, L"(Value)");

            refused->Begin();
            other->Begin();
        });
        error->WaitForDefault();
        wh->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(stoppedInHandler, L"UnhandledException should have stopped the other storyboard.");
            VERIFY_ARE_EQUAL(12.0, ring->Value, L"A stopped animation must keep its base value instead of being overwritten by the failed frame.");
            if (refused) { refused->Stop(); }
            if (other) { other->Stop(); }
            wh->WindowContent = nullptr;
        });
        wh->WaitForIdle();
    }

    void CoreServicesAnimationIntegrationTests::WindowGetsIdleAfterErrorInLastAnimatedValue()
    {
        // No TestCleanupWrapper: it would wait for minutes if the window doesn't get idle.
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        auto error = std::make_shared<Event>();
        xaml_controls::ProgressRing^ ring = nullptr;
        Storyboard^ storyboard = nullptr;
        wf::EventRegistrationToken unhandledToken = {};
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            xaml::Application::Current->UnhandledException -= unhandledToken;
            if (storyboard)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            ring = nullptr;
        });

        RunOnUIThread([&]()
        {
            unhandledToken = HandleUnhandledErrors(error);
            ring = ref new xaml_controls::ProgressRing();
            ring->IsIndeterminate = false;
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(ring);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto thrown = std::make_shared<bool>(false);
            ring->RegisterPropertyChangedCallback(xaml_controls::ProgressRing::ValueProperty, ref new xaml::DependencyPropertyChangedCallback(
                [thrown](xaml::DependencyObject^, xaml::DependencyProperty^)
                {
                    if (!*thrown)
                    {
                        *thrown = true;
                        throw ref new Platform::FailureException();
                    }
                }));

            storyboard = ref new Storyboard();
            auto value = MakeDoubleAnimation(42);
            value->EnableDependentAnimation = true;
            AppendAnimation(storyboard, value, ring, L"(Value)");
            storyboard->Begin();
        });
        error->WaitForDefault();

        // Storyboard.Stop would hide a window that doesn't get idle, so it comes later.
        wh->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(42.0, ring->Value);
            storyboard->Stop();
            wh->WindowContent = nullptr;
        });
        wh->WaitForIdle();
        VERIFY_ARE_EQUAL(1, error->TimesFired());
    }

    void CoreServicesAnimationIntegrationTests::SeekWorksAgainAfterRefusedValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        xaml_controls::Border^ border = nullptr;
        Storyboard^ storyboard = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            if (storyboard)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            border = nullptr;
        });

        RunOnUIThread([&]()
        {
            border = ref new xaml_controls::Border();
            wh->WindowContent = border;

            auto padding = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            padding->Duration = DurationFromSeconds(1);
            AppendPaddingKeyFrame(padding, 0.1, 5);
            AppendPaddingKeyFrame(padding, 0.5, -1);
            storyboard = ref new Storyboard();
            AppendAnimation(storyboard, padding, border, L"Padding");
            storyboard->Begin();
            storyboard->Pause();
        });
        wh->WaitForIdle();

        HRESULT refusedSeek = E_PENDING;
        HRESULT otherSeek = E_PENDING;
        double otherPadding = -1;
        RunOnUIThread([&]()
        {
            refusedSeek = CaptureHResult([&]() { storyboard->SeekAlignedToLastTick(TimeSpanFromSeconds(0.6)); });
            otherSeek = CaptureHResult([&]() { storyboard->SeekAlignedToLastTick(TimeSpanFromSeconds(0.2)); });
            otherPadding = border->Padding.Top;
            storyboard->Stop();
        });
        wh->WaitForIdle();

        LOG_OUTPUT(L"Seek to the refused value: 0x%08x, to the other one: 0x%08x, padding %f", refusedSeek, otherSeek, otherPadding);
        VERIFY_IS_TRUE(FAILED(refusedSeek) && refusedSeek != E_PENDING);
        VERIFY_SUCCEEDED(otherSeek);
        VERIFY_ARE_EQUAL(5.0, otherPadding, L"The second seek sets the value of its time.");
    }

    void CoreServicesAnimationIntegrationTests::ThrowingCallbacksDoNotHoldBackOtherAnimatedValues()
    {
        // No TestCleanupWrapper: it would wait for minutes if the window doesn't get idle.
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        auto error = std::make_shared<Event>();
        auto calls = std::make_shared<int>(0);
        auto callsAtFirstError = std::make_shared<int>(-1);
        xaml_controls::ProgressRing^ first = nullptr;
        xaml_controls::ProgressRing^ second = nullptr;
        Storyboard^ storyboard = nullptr;
        wf::EventRegistrationToken unhandledToken = {};
        wf::EventRegistrationToken firstErrorToken = {};
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            xaml::Application::Current->UnhandledException -= unhandledToken;
            xaml::Application::Current->UnhandledException -= firstErrorToken;
            if (storyboard)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            first = nullptr;
            second = nullptr;
        });

        RunOnUIThread([&]()
        {
            unhandledToken = HandleUnhandledErrors(error);
            firstErrorToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
                [calls, callsAtFirstError](Platform::Object^, xaml::UnhandledExceptionEventArgs^)
                {
                    if (*callsAtFirstError < 0)
                    {
                        *callsAtFirstError = *calls;
                    }
                });
            first = ref new xaml_controls::ProgressRing();
            first->IsIndeterminate = false;
            second = ref new xaml_controls::ProgressRing();
            second->IsIndeterminate = false;
            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(first);
            root->Children->Append(second);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto callback = ref new xaml::DependencyPropertyChangedCallback(
                [calls](xaml::DependencyObject^, xaml::DependencyProperty^)
                {
                    // Only for the two animated values, not when Stop restores the base values.
                    if (++*calls <= 2)
                    {
                        throw ref new Platform::FailureException();
                    }
                });
            first->RegisterPropertyChangedCallback(xaml_controls::ProgressRing::ValueProperty, callback);
            second->RegisterPropertyChangedCallback(xaml_controls::ProgressRing::ValueProperty, callback);

            storyboard = ref new Storyboard();
            for (auto ring : { first, second })
            {
                auto value = MakeDoubleAnimation(42);
                value->EnableDependentAnimation = true;
                AppendAnimation(storyboard, value, ring, L"(Value)");
            }
            storyboard->Begin();
        });
        error->WaitForDefault();
        wh->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, *callsAtFirstError, L"Both values are set in the frame that fails.");
            VERIFY_ARE_EQUAL(42.0, first->Value);
            VERIFY_ARE_EQUAL(42.0, second->Value);
            storyboard->Stop();
            VERIFY_ARE_EQUAL(0.0, first->Value, L"Stopping the storyboard restores the first base value.");
            VERIFY_ARE_EQUAL(0.0, second->Value, L"Stopping the storyboard restores the second base value.");
            wh->WindowContent = nullptr;
        });
        wh->WaitForIdle();
    }

    void CoreServicesAnimationIntegrationTests::StoryboardBegunAgainByThrowingCallbackGoesOn()
    {
        // No TestCleanupWrapper: it would wait for minutes if the window doesn't get idle.
        DisableErrorReportingScopeGuard disableErrorReporting;
        const auto& wh = TestServices::WindowHelper;

        auto error = std::make_shared<Event>();
        xaml_controls::Border^ border = nullptr;
        Storyboard^ storyboard = nullptr;
        wf::EventRegistrationToken unhandledToken = {};
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            xaml::Application::Current->UnhandledException -= unhandledToken;
            if (storyboard)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            border = nullptr;
        });

        RunOnUIThread([&]() { unhandledToken = HandleUnhandledErrors(error); });

        // The first call is for the animated value, the second one for the base value that comes back when the animation
        // that failed is stopped.
        for (int beginningCall = 1; beginningCall <= 2; beginningCall++)
        {
            LOG_OUTPUT(L"> Call %d of the callback begins the storyboard again.", beginningCall);
            error->Reset();
            RunOnUIThread([&]()
            {
                if (storyboard)
                {
                    storyboard->Stop();
                }
                border = ref new xaml_controls::Border();
                border->Height = 20;
                auto root = ref new xaml_controls::StackPanel();
                root->Children->Append(border);
                wh->WindowContent = root;
            });
            wh->WaitForIdle();

            RunOnUIThread([&]()
            {
                storyboard = ref new Storyboard();
                auto height = MakeDoubleAnimation(40);
                height->EnableDependentAnimation = true;
                AppendAnimation(storyboard, height, border, L"Height");

                auto calls = std::make_shared<int>(0);
                Storyboard^ begunAgain = storyboard;
                border->RegisterPropertyChangedCallback(xaml::FrameworkElement::HeightProperty, ref new xaml::DependencyPropertyChangedCallback(
                    [calls, begunAgain, beginningCall](xaml::DependencyObject^, xaml::DependencyProperty^)
                    {
                        const int call = ++*calls;
                        if (call == beginningCall)
                        {
                            begunAgain->Begin();
                        }
                        if (call == 1)
                        {
                            throw ref new Platform::FailureException();
                        }
                    }));
                storyboard->Begin();
            });
            error->WaitForDefault();
            wh->WaitForIdle();

            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(40.0, border->Height, L"The value of the new run is there."); });
            VERIFY_ARE_EQUAL(1, error->TimesFired());
        }
    }

} } } } } }