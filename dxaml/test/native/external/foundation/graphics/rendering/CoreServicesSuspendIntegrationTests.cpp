// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreServicesSuspendIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <IslandCoreTestHelpers.h>
#include <atomic>
#include <vector>

#undef GetCurrentTime // windows.h macro; Storyboard::GetCurrentTime is used here.

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace IslandCoreTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    // Counts its own measure passes.
    ref class IntlMeasureCountingPanel : public xaml_controls::Panel
    {
    public:
        property int MeasureCount { int get() { return m_measureCount; } }

    protected:
        wf::Size MeasureOverride(wf::Size availableSize) override
        {
            m_measureCount++;
            return wf::Size(10, 10);
        }

    private:
        int m_measureCount = 0;
    };

    namespace
    {
        // Counts a static CompositionTarget event on the UI thread; detaches (on the UI thread) without throwing.
        class CompositionTargetEventCounter
        {
        public:
            explicit CompositionTargetEventCounter(bool surfaceContentsLost) : m_surfaceContentsLost(surfaceContentsLost) {}
            CompositionTargetEventCounter(const CompositionTargetEventCounter&) = delete;
            CompositionTargetEventCounter& operator=(const CompositionTargetEventCounter&) = delete;
            ~CompositionTargetEventCounter() { DetachNoThrow(); }

            void Attach()
            {
                auto count = m_count;
                RunOnUIThread([&]()
                {
                    if (m_surfaceContentsLost)
                    {
                        m_token = xaml_media::CompositionTarget::SurfaceContentsLost::add(
                            ref new wf::EventHandler<Platform::Object^>([count](Platform::Object^, Platform::Object^) { (*count)++; }));
                    }
                    else
                    {
                        m_token = xaml_media::CompositionTarget::Rendered::add(
                            ref new wf::EventHandler<xaml_media::RenderedEventArgs^>([count](Platform::Object^, xaml_media::RenderedEventArgs^) { (*count)++; }));
                    }
                });
            }

            void DetachNoThrow()
            {
                if (m_token.Value == 0)
                {
                    return;
                }
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (m_surfaceContentsLost)
                        {
                            xaml_media::CompositionTarget::SurfaceContentsLost::remove(m_token);
                        }
                        else
                        {
                            xaml_media::CompositionTarget::Rendered::remove(m_token);
                        }
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: removing a CompositionTarget handler failed.");
                }
                m_token = {};
            }

            int Count() const { return m_count->load(); }

        private:
            const bool m_surfaceContentsLost;
            std::shared_ptr<std::atomic<int>> m_count = std::make_shared<std::atomic<int>>(0);
            wf::EventRegistrationToken m_token = {};
        };

        // Changes the rectangle on each of three ticks and returns how many frames were rendered meanwhile.
        int CountFramesWhileChanging(xaml_shapes::Rectangle^ rect, const CompositionTargetEventCounter& frames)
        {
            const int before = frames.Count();
            for (int i = 0; i < 3; i++)
            {
                RunOnUIThread([&]()
                {
                    rect->Fill = ref new xaml_media::SolidColorBrush((i % 2 == 0) ? Microsoft::UI::Colors::Lime : Microsoft::UI::Colors::Blue);
                });
                TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            }
            const int rendered = frames.Count() - before;
            LOG_OUTPUT(L"  frames rendered: %d", rendered);
            return rendered;
        }

        INT64 ReadStoryboardTime(xaml_animation::Storyboard^ storyboard)
        {
            INT64 time = -1;
            RunOnUIThread([&]() { time = storyboard->GetCurrentTime().Duration; });
            return time;
        }
    }

    bool CoreServicesSuspendIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CoreServicesSuspendIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CoreServicesSuspendIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CoreServicesSuspendIntegrationTests::ReleaseGraphicsDeviceOnSuspendRestoresContentOnResume()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;
        const UINT32 red = 0xFFFF0000, blue = 0xFF0000FF, lime = 0xFF00FF00;

        xaml_controls::Canvas^ host = nullptr;
        xaml_shapes::Rectangle^ left = nullptr;
        xaml_imaging::SurfaceImageSource^ surfaceImageSource = nullptr;
        CompositionTargetEventCounter frames(false);
        CompositionTargetEventCounter contentsLost(true);
        auto restore = wil::scope_exit([&]()
        {
            try { wh->TriggerResume(); } catch (...) { LOG_OUTPUT(L"Cleanup: resume failed."); }
            frames.DetachNoThrow();
            contentsLost.DetachNoThrow();
            try
            {
                RunOnUIThread([&]() { host = nullptr; left = nullptr; surfaceImageSource = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing elements failed.");
            }
        });

        wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);
        wh->SimulateDisplayStatusChanged(true);
        RunOnUIThread([&]()
        {
            host = ref new xaml_controls::Canvas();
            host->Width = 200;
            host->Height = 100;
            left = ref new xaml_shapes::Rectangle();
            left->Width = 100;
            left->Height = 100;
            left->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            auto right = ref new xaml_shapes::Rectangle();
            right->Width = 100;
            right->Height = 100;
            right->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            xaml_controls::Canvas::SetLeft(right, 100);
            host->Children->Append(left);
            host->Children->Append(right);
            // An app surface whose content is lost when the device goes away.
            surfaceImageSource = ref new xaml_imaging::SurfaceImageSource(16, 16);
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(host);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        const auto before = CapturePixels(host);
        VERIFY_IS_TRUE(before.succeeded);
        VERIFY_ARE_EQUAL(200, before.width);
        VERIFY_ARE_EQUAL(100, before.height);
        VERIFY_ARE_EQUAL(red, before.At(50, 50));
        VERIFY_ARE_EQUAL(blue, before.At(150, 50));

        // Hiding XAML once creates the background-resource timer that a suspend stops.
        wh->SimulateDisplayStatusChanged(false);
        wh->SimulateDisplayStatusChanged(true);
        wh->WaitForIdle();
        frames.Attach();
        contentsLost.Attach();

        LOG_OUTPUT(L"> Control: a plain suspend/resume keeps the device, so surface content is not lost.");
        wh->TriggerSuspend(false /* isTriggeredByResourceTimer */, true /* allowOfferResources */);
        wh->TriggerResume();
        wh->WaitForIdle();
        VERIFY_ARE_EQUAL(0, contentsLost.Count());

        LOG_OUTPUT(L"> Suspend with ReleaseGraphicsDeviceOnSuspend, then change content while suspended.");
        {
            RuntimeEnabledFeatureOverride releaseDevice(RuntimeFeatureBehavior::RuntimeEnabledFeature::ReleaseGraphicsDeviceOnSuspend, true);
            wh->TriggerSuspend(false /* isTriggeredByResourceTimer */, true /* allowOfferResources */);
        }
        const int framesAtSuspend = frames.Count();
        RunOnUIThread([&]() { left->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Lime); });
        wh->SynchronouslyTickUIThread(3);
        VERIFY_ARE_EQUAL(0, frames.Count() - framesAtSuspend);
        VERIFY_ARE_EQUAL(0, contentsLost.Count());

        LOG_OUTPUT(L"> Resume: the device is recreated, the app is told its surface content was lost, rendering resumes.");
        wh->TriggerResume();
        for (int i = 0; i < 50 && (contentsLost.Count() == 0 || frames.Count() == framesAtSuspend); i++)
        {
            wh->SynchronouslyTickUIThread(1);
        }
        LOG_OUTPUT(L"  SurfaceContentsLost=%d, frames after resume=%d", contentsLost.Count(), frames.Count() - framesAtSuspend);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(contentsLost.Count(), 1);
        VERIFY_IS_GREATER_THAN(frames.Count() - framesAtSuspend, 0);
        wh->WaitForIdle();

        auto after = CapturePixels(host);
        for (int i = 0; i < 10 && after.At(50, 50) != lime; i++)
        {
            wh->WaitForIdle();
            after = CapturePixels(host);
        }
        VERIFY_IS_TRUE(after.succeeded);
        VERIFY_ARE_EQUAL(200, after.width);
        VERIFY_ARE_EQUAL(100, after.height);
        VERIFY_ARE_EQUAL(lime, after.At(50, 50));
        VERIFY_ARE_EQUAL(blue, after.At(150, 50));
    }

    void CoreServicesSuspendIntegrationTests::DisplayOffBeyondResourceTimeoutSoftSuspendsUntilShown()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        xaml_shapes::Rectangle^ rect = nullptr;
        xaml_animation::Storyboard^ storyboard = nullptr;
        xaml::DispatcherTimer^ timer = nullptr;
        auto timerTicks = std::make_shared<std::atomic<int>>(0);
        CompositionTargetEventCounter frames(false);
        // Runs before the cleanup wrapper's idle wait, which needs the display on and no running animation.
        auto restore = wil::scope_exit([&]()
        {
            try { wh->SimulateDisplayStatusChanged(true); } catch (...) { LOG_OUTPUT(L"Cleanup: display on failed."); }
            frames.DetachNoThrow();
            try
            {
                RunOnUIThread([&]()
                {
                    if (timer) { timer->Stop(); }
                    if (storyboard) { storyboard->Stop(); }
                    timer = nullptr;
                    storyboard = nullptr;
                    rect = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: stopping the storyboard failed.");
            }
        });

        wh->SimulateDisplayStatusChanged(true);
        RunOnUIThread([&]()
        {
            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 60;
            rect->Height = 40;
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
            animation->To = 0.2;
            wf::TimeSpan span;
            span.Duration = 600LL * 10000000LL;
            animation->Duration = xaml::DurationHelper::FromTimeSpan(span);
            xaml_animation::Storyboard::SetTarget(animation, rect);
            xaml_animation::Storyboard::SetTargetProperty(animation, L"(UIElement.Opacity)");
            storyboard = ref new xaml_animation::Storyboard();
            storyboard->Children->Append(animation);
            storyboard->Begin();

            timer = ref new xaml::DispatcherTimer();
            wf::TimeSpan interval;
            interval.Duration = 50LL * 10000LL;
            timer->Interval = interval;
            timer->Tick += ref new wf::EventHandler<Platform::Object^>([timerTicks](Platform::Object^, Platform::Object^) { (*timerTicks)++; });
            timer->Start();
        });
        frames.Attach();
        const INT64 t0 = ReadStoryboardTime(storyboard);
        wh->SynchronouslyTickUIThread(2);
        VERIFY_IS_GREATER_THAN(ReadStoryboardTime(storyboard), t0);

        LOG_OUTPUT(L"> Display off: nothing renders, but animations keep ticking at first.");
        wh->SimulateDisplayStatusChanged(false);
        // Baseline after the synchronous UI-thread transition, so frames the running storyboard raised before it are excluded.
        const int framesAtOff = frames.Count();
        const ULONGLONG offAt = ::GetTickCount64();
        const INT64 a0 = ReadStoryboardTime(storyboard);
        wh->SynchronouslyTickUIThread(1);
        const INT64 a1 = ReadStoryboardTime(storyboard);
        LOG_OUTPUT(L"  time right after display off: %lld -> %lld", a0, a1);
        VERIFY_IS_GREATER_THAN(a1, a0);

        LOG_OUTPUT(L"> Keep the display off past the background-resource timeout: XAML soft-suspends and stops ticking animations.");
        INT64 previous = a1;
        int unchangedReads = 0;
        while (unchangedReads < 4 && ::GetTickCount64() - offAt < 15000)
        {
            ::Sleep(250);
            wh->SynchronouslyTickUIThread(1);
            const INT64 now = ReadStoryboardTime(storyboard);
            unchangedReads = (now == previous) ? unchangedReads + 1 : 0;
            previous = now;
        }
        const long long frozenAfterMs = static_cast<long long>(::GetTickCount64() - offAt);
        LOG_OUTPUT(L"  animation time %lld unchanged for 4 reads, %lld ms after display off", previous, frozenAfterMs);
        VERIFY_ARE_EQUAL(4, unchangedReads);

        // The UI thread still ticks while soft-suspended: DispatcherTimers keep firing, animations stay frozen.
        const int ticksBefore = timerTicks->load();
        ::Sleep(300);
        wh->SynchronouslyTickUIThread(3);
        const int ticksWhileSuspended = timerTicks->load() - ticksBefore;
        LOG_OUTPUT(L"  DispatcherTimer ticks while soft-suspended: %d", ticksWhileSuspended);
        VERIFY_IS_GREATER_THAN(ticksWhileSuspended, 0);
        VERIFY_ARE_EQUAL(previous, ReadStoryboardTime(storyboard));
        VERIFY_ARE_EQUAL(0, frames.Count() - framesAtOff);

        LOG_OUTPUT(L"> Display on: animations and rendering resume.");
        wh->SimulateDisplayStatusChanged(true);
        INT64 resumed = previous;
        for (int i = 0; i < 50 && (resumed <= previous || frames.Count() == framesAtOff); i++)
        {
            wh->SynchronouslyTickUIThread(1);
            resumed = ReadStoryboardTime(storyboard);
        }
        VERIFY_IS_GREATER_THAN(resumed, previous);
        VERIFY_IS_GREATER_THAN(frames.Count() - framesAtOff, 0);
    }

    void CoreServicesSuspendIntegrationTests::VisibleIslandKeepsRenderingWhenCoreWindowHidden()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        xaml_shapes::Rectangle^ rect = nullptr;
        CompositionTargetEventCounter frames(false);
        auto restore = wil::scope_exit([&]()
        {
            try { wh->SetIsRenderEnabled(true); } catch (...) { LOG_OUTPUT(L"Cleanup: SetIsRenderEnabled failed."); }
            try { wh->SimulateXamlVisibilityChanged(true); } catch (...) { LOG_OUTPUT(L"Cleanup: visibility restore failed."); }
            frames.DetachNoThrow();
            try { RunOnUIThread([&]() { rect = nullptr; }); } catch (...) { LOG_OUTPUT(L"Cleanup: releasing elements failed."); }
        });

        wh->SimulateDisplayStatusChanged(true);
        RunOnUIThread([&]()
        {
            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 80;
            rect->Height = 50;
            rect->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(rect);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();
        frames.Attach();

        LOG_OUTPUT(L"> Visible");
        VERIFY_IS_GREATER_THAN(CountFramesWhileChanging(rect, frames), 0);

        LOG_OUTPUT(L"> Core window marked hidden: rendering stops");
        wh->SetIsRenderEnabled(false);
        VERIFY_ARE_EQUAL(0, CountFramesWhileChanging(rect, frames));

        LOG_OUTPUT(L"> Visibility notification: the hosting island is visible, so rendering resumes");
        wh->SimulateXamlVisibilityChanged(true);
        VERIFY_IS_GREATER_THAN(CountFramesWhileChanging(rect, frames), 0);

        LOG_OUTPUT(L"> XAML forced invisible: rendering stops");
        wh->SimulateXamlVisibilityChanged(false);
        VERIFY_ARE_EQUAL(0, CountFramesWhileChanging(rect, frames));

        LOG_OUTPUT(L"> Visible again through the island");
        wh->SimulateXamlVisibilityChanged(true);
        VERIFY_IS_GREATER_THAN(CountFramesWhileChanging(rect, frames), 0);
    }

    void CoreServicesSuspendIntegrationTests::HiddenHostStopsRenderingOnlyWhenCoreWindowAlsoHidden()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        xaml_shapes::Rectangle^ rect = nullptr;
        CompositionTargetEventCounter frames(false);
        HWND topLevel = nullptr;
        // The app hides and shows the window that hosts the test island.
        const auto setHostShown = [&](bool shown)
        {
            RunOnUIThread([&]() { ::ShowWindow(topLevel, shown ? SW_SHOWNA : SW_HIDE); });
        };
        auto restore = wil::scope_exit([&]()
        {
            if (topLevel)
            {
                try { setHostShown(true); } catch (...) { LOG_OUTPUT(L"Cleanup: showing the host window failed."); }
            }
            try { wh->SetIsRenderEnabled(true); } catch (...) { LOG_OUTPUT(L"Cleanup: SetIsRenderEnabled failed."); }
            try { wh->SimulateXamlVisibilityChanged(true); } catch (...) { LOG_OUTPUT(L"Cleanup: visibility restore failed."); }
            frames.DetachNoThrow();
            try { RunOnUIThread([&]() { rect = nullptr; }); } catch (...) { LOG_OUTPUT(L"Cleanup: releasing elements failed."); }
        });

        wh->SimulateDisplayStatusChanged(true);
        RunOnUIThread([&]()
        {
            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 80;
            rect->Height = 50;
            rect->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            auto root = ref new xaml_controls::Canvas();
            root->Children->Append(rect);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();
        RunOnUIThread([&]() { topLevel = HwndOf(rect->XamlRoot->ContentIslandEnvironment->AppWindowId); });
        VERIFY_IS_NOT_NULL(topLevel);
        frames.Attach();

        // XamlRoot.IsHostVisible follows the hosting window asynchronously.
        const auto waitHostVisible = [&](bool expected)
        {
            for (int attempt = 0; attempt < 50; ++attempt)
            {
                bool visible = !expected;
                RunOnUIThread([&]() { visible = rect->XamlRoot->IsHostVisible; });
                if (visible == expected)
                {
                    return true;
                }
                wh->SynchronouslyTickUIThread(1);
                Sleep(50);
            }
            return false;
        };

        LOG_OUTPUT(L"> Control: the host window hidden while the core window is visible keeps rendering");
        setHostShown(false);
        VERIFY_IS_TRUE(waitHostVisible(false), L"Hiding the host window hides the island's host.");
        VERIFY_IS_GREATER_THAN(CountFramesWhileChanging(rect, frames), 0);
        setHostShown(true);
        VERIFY_IS_TRUE(waitHostVisible(true));

        LOG_OUTPUT(L"> Core window hidden, island visible: rendering continues");
        wh->SetIsRenderEnabled(false);
        wh->SimulateXamlVisibilityChanged(true);
        VERIFY_IS_GREATER_THAN(CountFramesWhileChanging(rect, frames), 0);

        LOG_OUTPUT(L"> Core window hidden and island host hidden: nothing is visible, rendering stops");
        setHostShown(false);
        VERIFY_IS_TRUE(waitHostVisible(false));
        VERIFY_ARE_EQUAL(0, CountFramesWhileChanging(rect, frames));

        LOG_OUTPUT(L"> Island host shown again: rendering resumes");
        setHostShown(true);
        VERIFY_IS_TRUE(waitHostVisible(true));
        VERIFY_IS_GREATER_THAN(CountFramesWhileChanging(rect, frames), 0);
    }

    void CoreServicesSuspendIntegrationTests::IntlSettingChangeRemeasuresWholeTree()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        // One counting panel right below the root and one nested deeper, so that only a whole-tree re-measure reaches both.
        IntlMeasureCountingPanel^ panel = nullptr;
        IntlMeasureCountingPanel^ nestedPanel = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]() { panel = nullptr; nestedPanel = nullptr; });

        HWND topLevel = nullptr;
        RunOnUIThread([&]()
        {
            panel = ref new IntlMeasureCountingPanel();
            nestedPanel = ref new IntlMeasureCountingPanel();
            auto border = ref new xaml_controls::Border();
            auto stack = ref new xaml_controls::StackPanel();
            stack->Children->Append(nestedPanel);
            border->Child = stack;
            // Custom panels need a public type as the window content.
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(panel);
            root->Children->Append(border);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();
        RunOnUIThread([&]() { topLevel = HwndOf(panel->XamlRoot->ContentIslandEnvironment->AppWindowId); });
        VERIFY_IS_NOT_NULL(topLevel);

        struct Counts
        {
            int top = -1;
            int nested = -1;
        };
        auto readCounts = [&]()
        {
            Counts counts;
            RunOnUIThread([&]() { counts.top = panel->MeasureCount; counts.nested = nestedPanel->MeasureCount; });
            LOG_OUTPUT(L"  measure counts: top %d, nested %d", counts.top, counts.nested);
            return counts;
        };
        auto sendSettingChange = [&](const wchar_t* setting)
        {
            DWORD_PTR result = 0;
            VERIFY_ARE_NOT_EQUAL(0LL, static_cast<LONGLONG>(::SendMessageTimeoutW(topLevel, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(setting), SMTO_ABORTIFHUNG, 10000, &result)));
            wh->SynchronouslyTickUIThread(2);
            wh->WaitForIdle();
        };

        const Counts initial = readCounts();
        VERIFY_IS_GREATER_THAN(initial.top, 0);
        VERIFY_IS_GREATER_THAN(initial.nested, 0);
        wh->SynchronouslyTickUIThread(2);
        const Counts idle = readCounts();
        VERIFY_ARE_EQUAL(initial.top, idle.top);
        VERIFY_ARE_EQUAL(initial.nested, idle.nested);

        LOG_OUTPUT(L"> Unrelated setting");
        sendSettingChange(L"Policy");
        const Counts afterPolicy = readCounts();
        VERIFY_ARE_EQUAL(initial.top, afterPolicy.top);
        VERIFY_ARE_EQUAL(initial.nested, afterPolicy.nested);

        LOG_OUTPUT(L"> Locale setting");
        sendSettingChange(L"intl");
        const Counts afterIntl = readCounts();
        VERIFY_IS_GREATER_THAN(afterIntl.top, afterPolicy.top);
        VERIFY_IS_GREATER_THAN(afterIntl.nested, afterPolicy.nested);

        LOG_OUTPUT(L"> The re-measure is not repeated on later frames");
        wh->SynchronouslyTickUIThread(2);
        const Counts later = readCounts();
        VERIFY_ARE_EQUAL(afterIntl.top, later.top);
        VERIFY_ARE_EQUAL(afterIntl.nested, later.nested);
    }

} } } } } }