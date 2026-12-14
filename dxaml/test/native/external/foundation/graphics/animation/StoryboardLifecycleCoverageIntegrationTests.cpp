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
#include <roapi.h>
#include <wrl.h>
#include <wrl\wrappers\corewrappers.h>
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

    // The parent starts three seconds after Begin (a margin for the checks made before it starts); the nested storyboard then
    // needs 0.3 s to reach its end value.
    RunOnUIThread([&]()
    {
        inner = MakeWidthStoryboard(rect, 3000000);
        outer = ref new Storyboard();
        outer->BeginTime = Ticks(30000000);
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

    auto completedCount = std::make_shared<std::atomic<int>>(0);
    RunOnUIThread([&]()
    {
        rect = MakeRectangle();
        storyboard = MakeWidthStoryboard(rect, 3000000);
        storyboard->Completed += ref new wf::EventHandler<Platform::Object^>([completedCount](Platform::Object^, Platform::Object^) { ++*completedCount; });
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

    // Resuming a storyboard that was never begun does not start it: after many frames it is still stopped, has not
    // changed the target and has not completed.
    wh->SynchronouslyTickUIThread(30);
    StoryboardSnapshot snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(c_startWidth, snapshot.width);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Stopped), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(0, completedCount->load());
    RunOnUIThread([&]() { storyboard->Begin(); });
    snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Active), static_cast<int>(snapshot.state));

    const bool reachedEnd = WaitForConditionOnUIThread([&]() { return rect->Width == c_endWidth; }, c_longPollTicks);
    VERIFY_IS_TRUE(reachedEnd);
    snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Filling), static_cast<int>(snapshot.state));
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return completedCount->load() >= 1; }, c_longPollTicks));
    VERIFY_ARE_EQUAL(1, completedCount->load());
}

void StoryboardLifecycleCoverageIntegrationTests::VerifyRunningStoryboardKeepsAdvancingAcrossPauseAndResume()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    xaml_shapes::Rectangle^ rect = nullptr;
    TranslateTransform^ translate = nullptr;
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
            rect = nullptr;
        });
    });

    // One dependent animation (the width) and one independent one (a translation) of six seconds in one storyboard, long
    // enough that it is still running when it is paused.
    auto completedCount = std::make_shared<std::atomic<int>>(0);
    RunOnUIThread([&]()
    {
        rect = MakeRectangle();
        translate = ref new TranslateTransform();
        rect->RenderTransform = translate;
        storyboard = MakeWidthStoryboard(rect, 60000000);
        auto slide = ref new DoubleAnimation();
        slide->From = 0.0;
        slide->To = 100.0;
        slide->Duration = DurationHelper::FromTimeSpan(Ticks(60000000));
        Storyboard::SetTarget(slide, translate);
        Storyboard::SetTargetProperty(slide, L"X");
        storyboard->Children->Append(slide);
        storyboard->Completed += ref new wf::EventHandler<Platform::Object^>([completedCount](Platform::Object^, Platform::Object^) { ++*completedCount; });
        wh->WindowContent = rect;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(storyboard);

    struct State
    {
        ClockState clock = ClockState::Stopped;
        double width = 0;
        double x = 0;
    };
    auto observe = [&]()
    {
        State state;
        RunOnUIThread([&]()
        {
            state.clock = storyboard->GetCurrentState();
            state.width = rect->Width;
            state.x = translate->X;
        });
        return state;
    };

    RunOnUIThread([&]() { storyboard->Begin(); });
    LOG_OUTPUT(L"The animations are running.");
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return rect->Width > 15 && translate->X > 5; }, c_longPollTicks));

    LOG_OUTPUT(L"Resuming a storyboard that is running, not paused, changes nothing: the animations go on without a jump back.");
    const State beforeResume = observe();
    RunOnUIThread([&]() { storyboard->Resume(); });
    wh->SynchronouslyTickUIThread(3);
    const State afterResume = observe();
    VERIFY_IS_TRUE(afterResume.width >= beforeResume.width);
    VERIFY_IS_TRUE(afterResume.x >= beforeResume.x);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Active), static_cast<int>(afterResume.clock));
    VERIFY_ARE_EQUAL(0, completedCount->load());

    LOG_OUTPUT(L"Resuming at every frame does not hold the running animations back: they keep progressing and never go back.");
    State previous = afterResume;
    const State beforeRepeatedResume = afterResume;
    for (int frame = 0; frame < 12; ++frame)
    {
        RunOnUIThread([&]() { storyboard->Resume(); });
        wh->SynchronouslyTickUIThread(1);
        const State current = observe();
        VERIFY_IS_TRUE(current.width >= previous.width);
        VERIFY_IS_TRUE(current.x >= previous.x);
        VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Active), static_cast<int>(current.clock));
        previous = current;
    }
    LOG_OUTPUT(L"Width %.3f -> %.3f, x %.3f -> %.3f over twelve frames with a Resume in each",
        beforeRepeatedResume.width, previous.width, beforeRepeatedResume.x, previous.x);
    VERIFY_IS_TRUE(previous.width > beforeRepeatedResume.width);
    VERIFY_IS_TRUE(previous.x > beforeRepeatedResume.x);
    VERIFY_ARE_EQUAL(0, completedCount->load());
    const State beforePause = previous;
    RunOnUIThread([&]() { storyboard->Pause(); });
    wh->SynchronouslyTickUIThread(5);
    const State paused = observe();
    wh->SynchronouslyTickUIThread(40);
    const State stillPaused = observe();
    LOG_OUTPUT(L"Paused: width %.3f, x %.3f; later: width %.3f, x %.3f", paused.width, paused.x, stillPaused.width, stillPaused.x);
    VERIFY_ARE_EQUAL(paused.width, stillPaused.width);
    VERIFY_ARE_EQUAL(paused.x, stillPaused.x);
    VERIFY_IS_TRUE(paused.width >= beforePause.width && paused.width < c_endWidth);
    VERIFY_ARE_EQUAL(0, completedCount->load());

    LOG_OUTPUT(L"Resumed, it continues from where it stopped, to the end, and completes once.");
    RunOnUIThread([&]() { storyboard->Resume(); });
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return rect->Width > paused.width + 3 && translate->X > paused.x + 3; }, c_longPollTicks));
    const bool reachedEnd = WaitForConditionOnUIThread([&]() { return rect->Width == c_endWidth && translate->X == 100.0; }, c_longPollTicks);
    VERIFY_IS_TRUE(reachedEnd);
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return completedCount->load() >= 1; }, c_longPollTicks));
    const State finished = observe();
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Filling), static_cast<int>(finished.clock));
    VERIFY_ARE_EQUAL(1, completedCount->load());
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

void StoryboardLifecycleCoverageIntegrationTests::VerifyFinishedStoryboardCanBePausedAndResumedAndStillBeStopped()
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

    auto completedCount = std::make_shared<std::atomic<int>>(0);
    RunOnUIThread([&]()
    {
        rect = MakeRectangle();
        storyboard = MakeWidthStoryboard(rect, 2000000);   // 0.2 s
        storyboard->Completed += ref new wf::EventHandler<Platform::Object^>([completedCount](Platform::Object^, Platform::Object^) { ++*completedCount; });
        wh->WindowContent = rect;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(storyboard);

    RunOnUIThread([&]() { storyboard->Begin(); });
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return completedCount->load() >= 1; }, c_longPollTicks));
    wh->SynchronouslyTickUIThread(5);
    StoryboardSnapshot snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Filling), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(c_endWidth, snapshot.width);

    LOG_OUTPUT(L"The storyboard has finished and holds its end value. Pausing and resuming it succeeds and changes nothing.");
    HRESULT pauseResult = E_FAIL;
    HRESULT resumeResult = E_FAIL;
    RunOnUIThread([&]() { pauseResult = HResultOf([&]() { storyboard->Pause(); }); });
    wh->SynchronouslyTickUIThread(3);
    RunOnUIThread([&]() { resumeResult = HResultOf([&]() { storyboard->Resume(); }); });
    wh->SynchronouslyTickUIThread(5);
    VERIFY_ARE_EQUAL(S_OK, pauseResult);
    VERIFY_ARE_EQUAL(S_OK, resumeResult);
    snapshot = Snapshot(storyboard, rect);
    LOG_OUTPUT(L"After Resume: state %d, width %.1f, Completed raised %d times", static_cast<int>(snapshot.state), snapshot.width, completedCount->load());
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Filling), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(c_endWidth, snapshot.width);
    VERIFY_ARE_EQUAL(1, completedCount->load());

    LOG_OUTPUT(L"Stopping it still undoes the animation.");
    RunOnUIThread([&]() { storyboard->Stop(); });
    snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Stopped), static_cast<int>(snapshot.state));
    VERIFY_ARE_EQUAL(c_startWidth, snapshot.width);

    LOG_OUTPUT(L"It can be begun again and runs to its end value once more.");
    RunOnUIThread([&]() { storyboard->Begin(); });
    VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return completedCount->load() >= 2; }, c_longPollTicks));
    snapshot = Snapshot(storyboard, rect);
    VERIFY_ARE_EQUAL(c_endWidth, snapshot.width);
    VERIFY_ARE_EQUAL(2, completedCount->load());
}

void StoryboardLifecycleCoverageIntegrationTests::VerifyBareThemeAnimationBaseFromMarkupHasNoTimelinesToBegin()
{
    TestCleanupWrapper cleanup;
    const wchar_t* const c_className = L"Microsoft.UI.Xaml.Media.Animation.ThemeAnimationBase";

    // Counts the interfaces an object lists with GetIids that it fails to return from QueryInterface (0 if all work).
    auto countUnsupportedListedInterfaces = [](IInspectable* object, ULONG* listed)
    {
        ULONG count = 0;
        IID* iids = nullptr;
        VERIFY_SUCCEEDED(object->GetIids(&count, &iids));
        int unsupported = 0;
        for (ULONG i = 0; i < count; ++i)
        {
            Microsoft::WRL::ComPtr<IUnknown> unknown;
            if (FAILED(object->QueryInterface(iids[i], &unknown)))
            {
                ++unsupported;
            }
        }
        CoTaskMemFree(iids);
        *listed = count;
        return unsupported;
    };

    ULONG factoryInterfaces = 0;
    int factoryUnsupported = -1;
    ULONG instanceInterfaces = 0;
    int instanceUnsupported = -1;
    std::wstring instanceClassName;
    std::wstring attachedNameReadBack;
    std::wstring targetNameReadBack;
    HRESULT beginResult = S_OK;
    ClockState state = ClockState::Active;
    RunOnUIThread([&]()
    {
        Microsoft::WRL::ComPtr<IInspectable> factory;
        VERIFY_SUCCEEDED(RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(c_className).Get(), IID_PPV_ARGS(&factory)));
        factoryUnsupported = countUnsupportedListedInterfaces(factory.Get(), &factoryInterfaces);

        auto storyboard = safe_cast<Storyboard^>(xaml_markup::XamlReader::Load(ref new Platform::String(
            L"<Storyboard xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><ThemeAnimationBase/></Storyboard>")));
        VERIFY_ARE_EQUAL(1u, storyboard->Children->Size);
        auto animation = storyboard->Children->GetAt(0);
        instanceClassName = animation->GetType()->FullName->Data();
        instanceUnsupported = countUnsupportedListedInterfaces(reinterpret_cast<IInspectable*>(animation), &instanceInterfaces);

        beginResult = HResultOf([&]() { storyboard->Begin(); });
        state = storyboard->GetCurrentState();
        storyboard->Stop();

        // Attached properties can be set on the instance like on any other timeline.
        Automation::AutomationProperties::SetName(animation, L"bare");
        attachedNameReadBack = Automation::AutomationProperties::GetName(animation)->Data();
        Storyboard::SetTargetName(animation, L"target");
        targetNameReadBack = Storyboard::GetTargetName(animation)->Data();
    });
    LOG_OUTPUT(L"Factory lists %d interfaces, instance %d, Begin returned 0x%08X", static_cast<int>(factoryInterfaces), static_cast<int>(instanceInterfaces), beginResult);
    VERIFY_IS_TRUE(factoryInterfaces > 0);
    VERIFY_ARE_EQUAL(0, factoryUnsupported);
    VERIFY_IS_TRUE(instanceInterfaces > 0);
    VERIFY_ARE_EQUAL(0, instanceUnsupported);
    VERIFY_ARE_EQUAL(std::wstring(c_className), instanceClassName);
    VERIFY_ARE_EQUAL(std::wstring(L"bare"), attachedNameReadBack);
    VERIFY_ARE_EQUAL(std::wstring(L"target"), targetNameReadBack);
    VERIFY_IS_TRUE(FAILED(beginResult), L"A storyboard holding only a bare ThemeAnimationBase cannot begin.");
    VERIFY_ARE_EQUAL(static_cast<int>(ClockState::Stopped), static_cast<int>(state));
}

} } } } } }
