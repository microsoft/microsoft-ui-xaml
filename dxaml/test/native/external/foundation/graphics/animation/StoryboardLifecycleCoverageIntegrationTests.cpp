// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "StoryboardLifecycleCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include "../CoverageScenarioSharedHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <GuardedUIThreadHelpers.h>
#include <functional>
#include <atomic>
#include <memory>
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

    // E_NER_INVALID_OPERATION: the error for an operation that is not valid on a nested storyboard.
    const HRESULT c_invalidOperation = static_cast<HRESULT>(0x800F1000);

    const double c_startWidth = 10;
    const double c_endWidth = 50;
    // Polling bound for animations that last about one second: each UI tick is about one frame.
    const int c_longPollTicks = 600;

    // Animates the width of rect from c_startWidth to c_endWidth; dependent, so the value is visible on the DP.
    Storyboard^ MakeWidthStoryboard(xaml_shapes::Rectangle^ rect, int64 durationTicks)
    {
        auto animation = ref new DoubleAnimation();
        animation->From = c_startWidth;
        animation->To = c_endWidth;
        animation->EnableDependentAnimation = true;
        animation->Duration = DurationHelper::FromTimeSpan(Ticks(durationTicks));
        Storyboard::SetTarget(animation, rect);
        Storyboard::SetTargetProperty(animation, L"Width");
        auto storyboard = ref new Storyboard();
        storyboard->Children->Append(animation);
        return storyboard;
    }

    xaml_shapes::Rectangle^ MakeRectangle()
    {
        auto rect = ref new xaml_shapes::Rectangle();
        rect->Width = c_startWidth;
        rect->Height = 10;
        rect->Fill = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0, 0));
        return rect;
    }

    struct StoryboardSnapshot
    {
        ClockState state = ClockState::Stopped;
        double width = 0;
    };

    // The state of the storyboard and the width of the rectangle, read on the UI thread so that they can be verified on the test thread.
    StoryboardSnapshot Snapshot(Storyboard^ storyboard, xaml_shapes::Rectangle^ rect)
    {
        StoryboardSnapshot snapshot;
        RunOnUIThread([&]()
        {
            snapshot.state = storyboard->GetCurrentState();
            snapshot.width = rect->Width;
        });
        return snapshot;
    }
}

bool StoryboardLifecycleCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool StoryboardLifecycleCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool StoryboardLifecycleCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void StoryboardLifecycleCoverageIntegrationTests::VerifyNestedStoryboardRejectsControlCallsAndFollowsDelayedParent()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    xaml_shapes::Rectangle^ rect = nullptr;
    Storyboard^ outer = nullptr;
    Storyboard^ inner = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (outer != nullptr)
            {
                outer->Stop();
            }
            outer = nullptr;
            inner = nullptr;
            rect = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        rect = MakeRectangle();
        wh->WindowContent = rect;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(rect);

    // The parent starts one second after Begin; the nested storyboard then needs 0.3 s to reach its end value.
    RunOnUIThread([&]()
    {
        inner = MakeWidthStoryboard(rect, 3000000);
        outer = ref new Storyboard();
        outer->BeginTime = Ticks(10000000);
        outer->Children->Append(inner);
        outer->Begin();
    });
    wh->SynchronouslyTickUIThread(3);

    auto verifyNestedCallsRejected = [&](const wchar_t* phase)
    {
        LOG_OUTPUT(L"Nested storyboard calls %s.", phase);
        std::vector<std::pair<const wchar_t*, HRESULT>> results;
        RunOnUIThread([&]()
        {
            results.push_back({ L"Begin", HResultOf([&]() { inner->Begin(); }) });
            results.push_back({ L"Pause", HResultOf([&]() { inner->Pause(); }) });
            results.push_back({ L"Resume", HResultOf([&]() { inner->Resume(); }) });
            results.push_back({ L"Seek", HResultOf([&]() { inner->Seek(Ticks(1000000)); }) });
            results.push_back({ L"SeekAlignedToLastTick", HResultOf([&]() { inner->SeekAlignedToLastTick(Ticks(1000000)); }) });
            results.push_back({ L"Stop", HResultOf([&]() { inner->Stop(); }) });
        });
        VERIFY_ARE_EQUAL(6u, static_cast<unsigned int>(results.size()));
        for (const auto& result : results)
        {
            LOG_OUTPUT(L"%s returned 0x%08X", result.first, result.second);
            VERIFY_ARE_EQUAL(c_invalidOperation, result.second);
        }
    };

    LOG_OUTPUT(L"The parent is delayed: it is running, but the nested animation has not started.");
    StoryboardSnapshot snapshot = Snapshot(outer, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Active), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(c_startWidth, snapshot.width);
    verifyNestedCallsRejected(L"before the delayed parent starts them");
    snapshot = Snapshot(outer, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Active), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(c_startWidth, snapshot.width);

    LOG_OUTPUT(L"After the delay the parent runs the nested animation to its end value.");
    const bool reachedEnd = WaitForConditionOnUIThread([&]() { return rect->Width == c_endWidth; }, c_longPollTicks);
    VERIFY_IS_TRUE(reachedEnd);
    verifyNestedCallsRejected(L"after the parent started them");
    snapshot = Snapshot(outer, rect);
    VERIFY_ARE_EQUAL(c_endWidth, snapshot.width);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Filling), static_cast<int>(snapshot.state));

    LOG_OUTPUT(L"Stopping the parent undoes the nested animation.");
    RunOnUIThread([&]() { outer->Stop(); });
    snapshot = Snapshot(outer, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Stopped), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(c_startWidth, snapshot.width);
}

void StoryboardLifecycleCoverageIntegrationTests::VerifyStoryboardPausedAndResumedBeforeBeginStillBegins()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    xaml_shapes::Rectangle^ rect = nullptr;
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
            rect = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        rect = MakeRectangle();
        storyboard = MakeWidthStoryboard(rect, 3000000);
        wh->WindowContent = rect;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(storyboard);

    std::vector<std::pair<const wchar_t*, HRESULT>> pauseResume;
    std::vector<ClockState> states;
    RunOnUIThread([&]()
    {
        states.push_back(storyboard->GetCurrentState());
        pauseResume.push_back({ L"Pause", HResultOf([&]() { storyboard->Pause(); }) });
        states.push_back(storyboard->GetCurrentState());
        pauseResume.push_back({ L"Resume", HResultOf([&]() { storyboard->Resume(); }) });
        states.push_back(storyboard->GetCurrentState());
    });
    LOG_OUTPUT(L"Pause and Resume before Begin succeed and leave the storyboard stopped.");
    VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(pauseResume.size()));
    VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(states.size()));
    for (const auto& call : pauseResume)
    {
        LOG_OUTPUT(L"%s returned 0x%08X", call.first, call.second);
        VERIFY_ARE_EQUAL(S_OK, call.second);
    }
    for (ClockState state : states)
    {
        VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Stopped), static_cast<int>(state));
    }
    wh->SynchronouslyTickUIThread(3);
    StoryboardSnapshot snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(c_startWidth, snapshot.width);
    RunOnUIThread([&]() { storyboard->Begin(); });
    snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Active), static_cast<int>(snapshot.state));

    const bool reachedEnd = WaitForConditionOnUIThread([&]() { return rect->Width == c_endWidth; }, c_longPollTicks);
    VERIFY_IS_TRUE(reachedEnd);
    snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Filling), static_cast<int>(snapshot.state));
}

void StoryboardLifecycleCoverageIntegrationTests::VerifyDispatcherTimerKeepsTickingAcrossSuspendAndResumeOfAnimations()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    auto ticks = std::make_shared<std::atomic<int>>(0);
    DispatcherTimer^ timer = nullptr;
    bool suspended = false;
    auto release = wil::scope_exit([&]()
    {
        try
        {
            if (suspended)
            {
                wh->SimulateResumeToResumeAnimations();
            }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Resuming the animations failed.");
        }
        ReleaseOnUIThread([&]()
        {
            if (timer != nullptr)
            {
                timer->Stop();
            }
            timer = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        wh->WindowContent = MakeRectangle();
        timer = ref new DispatcherTimer();
        timer->Interval = Ticks(500000);   // 50 ms
        timer->Tick += ref new wf::EventHandler<Platform::Object^>([ticks](Platform::Object^, Platform::Object^)
        {
            ++*ticks;
        });
        timer->Start();
    });
    VERIFY_IS_NOT_NULL(timer);

    LOG_OUTPUT(L"The timer ticks.");
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return ticks->load() >= 2; }, c_longPollTicks));

    LOG_OUTPUT(L"Suspending the animations leaves the timer running.");
    wh->SimulateSuspendToPauseAnimations();
    suspended = true;
    const int ticksAtSuspend = ticks->load();
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return ticks->load() >= ticksAtSuspend + 2; }, c_longPollTicks));

    LOG_OUTPUT(L"Resuming them leaves it running as well.");
    wh->SimulateResumeToResumeAnimations();
    suspended = false;
    const int ticksAtResume = ticks->load();
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return ticks->load() >= ticksAtResume + 2; }, c_longPollTicks));

    LOG_OUTPUT(L"Stopping the timer stops the ticks.");
    RunOnUIThread([&]() { timer->Stop(); });
    wh->SynchronouslyTickUIThread(2);
    const int ticksAfterStop = ticks->load();
    // Wait for several timer intervals (50 ms each) of wall-clock time, bounded, so that a tick that was still due would show.
    const ULONGLONG waitStart = GetTickCount64();
    while (GetTickCount64() - waitStart < 400)
    {
        wh->SynchronouslyTickUIThread(1);
    }
    VERIFY_ARE_EQUAL(ticksAfterStop, ticks->load());
}

} } } } } }
