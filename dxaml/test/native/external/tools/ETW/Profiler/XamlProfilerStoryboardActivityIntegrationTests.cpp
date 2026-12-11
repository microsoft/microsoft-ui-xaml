// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlProfilerStoryboardActivityIntegrationTests.h"
#include "XamlProfilerTraceSession.h"
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>
#include <string>
#include <vector>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media::Animation;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace Profiler {

    namespace
    {
        constexpr wchar_t c_storyboardActivity[] = L"StoryboardActivity";
        constexpr wchar_t c_trackedName[] = L"TrackedStoryboard";
        constexpr wchar_t c_lateName[] = L"LateStoryboard";
        constexpr wchar_t c_transientName[] = L"TransientStoryboard";

        std::vector<ProfilerEvent> EventsNamed(const std::vector<ProfilerEvent>& events, const wchar_t* storyboardName)
        {
            std::vector<ProfilerEvent> result;
            for (const auto& e : events)
            {
                if (e.storyboardName == storyboardName)
                {
                    result.push_back(e);
                }
            }
            return result;
        }

        // Index of the first event at or after start with the given operation, or events.size().
        size_t FindOperation(const std::vector<ProfilerEvent>& events, const wchar_t* operation, size_t start = 0)
        {
            for (size_t i = start; i < events.size(); ++i)
            {
                if (events[i].operation == operation)
                {
                    return i;
                }
            }
            return events.size();
        }

        void LogEvents(const std::vector<ProfilerEvent>& events)
        {
            LOG_OUTPUT(L"%u StoryboardActivity events were delivered.", static_cast<unsigned int>(events.size()));
            for (const auto& e : events)
            {
                LOG_OUTPUT(L"  id=%I64u run=%I64u op='%s' name='%s' state='%s' paused=%d children=%u",
                    e.storyboardId, e.runId, e.operation.c_str(), e.storyboardName.c_str(), e.state.c_str(), e.isPaused ? 1 : 0, e.childCount);
            }
        }

        // Every event of one storyboard carries the same nonzero id and object address and the storyboard's single child.
        uint64_t VerifySingleIdentity(const std::vector<ProfilerEvent>& events)
        {
            VERIFY_IS_FALSE(events.empty());
            const uint64_t id = events[0].storyboardId;
            VERIFY_ARE_NOT_EQUAL(0ULL, static_cast<unsigned long long>(id));
            VERIFY_ARE_NOT_EQUAL(0ULL, static_cast<unsigned long long>(events[0].objectAddress));
            for (const auto& e : events)
            {
                VERIFY_ARE_EQUAL(id, e.storyboardId, L"All events of one storyboard carry the same storyboard id.");
                VERIFY_ARE_EQUAL(events[0].objectAddress, e.objectAddress);
                VERIFY_ARE_EQUAL(1u, e.childCount, L"ChildCount is the storyboard's number of animations.");
            }
            return id;
        }
    }

    bool XamlProfilerStoryboardActivityIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlProfilerStoryboardActivityIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlProfilerStoryboardActivityIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlProfilerStoryboardActivityIntegrationTests::StoryboardRunsStayDistinctAcrossTracingSessions()
    {
        TestCleanupWrapper cleanup;

        Storyboard^ tracked = nullptr;
        Storyboard^ late = nullptr;
        Storyboard^ transient = nullptr;
        Storyboard^ untraced = nullptr;
        RunOnUIThread([&]()
        {
            auto root = safe_cast<Grid^>(Markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Grid.Resources>"
                L"    <Storyboard x:Name='TrackedStoryboard'>"
                L"      <DoubleAnimation Storyboard.TargetName='TrackedTarget' Storyboard.TargetProperty='Opacity' From='1' To='0' Duration='0:0:30'/>"
                L"    </Storyboard>"
                L"    <Storyboard x:Name='LateStoryboard'>"
                L"      <DoubleAnimation Storyboard.TargetName='LateTarget' Storyboard.TargetProperty='Opacity' From='1' To='0' Duration='0:0:30'/>"
                L"    </Storyboard>"
                L"  </Grid.Resources>"
                L"  <Border x:Name='TrackedTarget' Width='50' Height='50' Background='Red' HorizontalAlignment='Left'/>"
                L"  <Border x:Name='LateTarget' Width='50' Height='50' Background='Blue' HorizontalAlignment='Right'/>"
                L"</Grid>"));
            tracked = safe_cast<Storyboard^>(root->Resources->Lookup(ref new Platform::String(c_trackedName)));
            late = safe_cast<Storyboard^>(root->Resources->Lookup(ref new Platform::String(c_lateName)));

            transient = safe_cast<Storyboard^>(Markup::XamlReader::Load(
                L"<Storyboard x:Name='TransientStoryboard' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <DoubleAnimation Storyboard.TargetProperty='Opacity' From='1' To='0' Duration='0:0:30'/>"
                L"</Storyboard>"));
            Storyboard::SetTarget(transient->Children->GetAt(0), safe_cast<Border^>(root->FindName(L"TrackedTarget")));

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto stopStoryboards = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (Storyboard^ storyboard : { tracked, late, transient, untraced })
                    {
                        if (storyboard != nullptr)
                        {
                            storyboard->Stop();
                        }
                    }
                    tracked = nullptr;
                    late = nullptr;
                    transient = nullptr;
                    untraced = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        // WaitForIdle also waits for running animations to complete, so the steps tick the UI thread instead. The
        // trace events are written synchronously by the storyboard calls; the ticks let the active storyboards update.
        auto step = [](std::function<void()> action)
        {
            RunOnUIThread(action);
            TestServices::WindowHelper->SynchronouslyTickUIThread(2);
        };

        // Before any tracing: the late storyboard runs once, and a storyboard that never ran is released.
        step([&]() { late->Begin(); });
        step([&]() { late->Stop(); });
        RunOnUIThread([]()
        {
            Storyboard^ neverRun = ref new Storyboard();
            neverRun = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        // First traced session: two runs of the tracked storyboard, the first one paused and resumed.
        std::vector<ProfilerEvent> firstSession;
        {
            XamlProfilerTraceSession session(c_storyboardActivity);
            session.Start();
            step([&]() { tracked->Begin(); });
            step([&]() { tracked->Pause(); });
            step([&]() { tracked->Resume(); });
            step([&]() { tracked->Stop(); });
            step([&]() { tracked->Begin(); });
            step([&]() { tracked->Stop(); });
            firstSession = session.StopAndCollect();
        }
        LOG_OUTPUT(L"First tracing session:");
        LogEvents(firstSession);

        VERIFY_IS_TRUE(EventsNamed(firstSession, c_lateName).empty(), L"A storyboard that was not begun reports nothing.");
        const auto trackedFirst = EventsNamed(firstSession, c_trackedName);
        const uint64_t trackedId = VerifySingleIdentity(trackedFirst);

        // The operations are reported in the order they were requested.
        const wchar_t* expectedOrder[] = { L"BeginRequested", L"Begin", L"PauseRequested", L"ResumeRequested", L"StopRequested", L"BeginRequested", L"Begin", L"StopRequested" };
        std::vector<size_t> positions;
        size_t next = 0;
        for (const wchar_t* operation : expectedOrder)
        {
            const size_t found = FindOperation(trackedFirst, operation, next);
            LOG_OUTPUT(L"Looking for '%s' from event %u.", operation, static_cast<unsigned int>(next));
            VERIFY_IS_LESS_THAN(found, trackedFirst.size(), L"The operation was reported after the previous one.");
            positions.push_back(found);
            next = found + 1;
        }

        const ProfilerEvent& paused = trackedFirst[positions[2]];
        VERIFY_ARE_EQUAL(std::wstring(L"Paused"), paused.state);
        VERIFY_IS_TRUE(paused.isPaused);
        const ProfilerEvent& resumed = trackedFirst[positions[3]];
        VERIFY_IS_FALSE(resumed.isPaused);
        VERIFY_ARE_NOT_EQUAL(std::wstring(L"Paused"), resumed.state);
        for (size_t stopIndex : { positions[4], positions[7] })
        {
            VERIFY_ARE_EQUAL(std::wstring(L"Stopped"), trackedFirst[stopIndex].state);
            VERIFY_IS_FALSE(trackedFirst[stopIndex].isPaused);
        }

        // Each Begin starts a new run; every event between two Begins belongs to the earlier run.
        const uint64_t firstRun = trackedFirst[positions[0]].runId;
        VERIFY_IS_GREATER_THAN_OR_EQUAL(firstRun, 1ULL);
        for (size_t i = positions[0]; i < trackedFirst.size(); ++i)
        {
            VERIFY_ARE_EQUAL(i < positions[5] ? firstRun : firstRun + 1, trackedFirst[i].runId, L"Events carry the run of the latest Begin.");
        }

        // With tracing off: one more run of the tracked storyboard, and the first run of the late storyboard.
        step([&]() { tracked->Begin(); });
        step([&]() { tracked->Stop(); });
        step([&]() { late->Begin(); });
        step([&]() { late->Stop(); });
        RunOnUIThread([&]() { untraced = ref new Storyboard(); });

        // Second traced session.
        std::vector<ProfilerEvent> secondSession;
        {
            XamlProfilerTraceSession session(c_storyboardActivity);
            session.Start();
            step([&]() { tracked->Begin(); });
            step([&]() { tracked->Stop(); });
            step([&]() { late->Begin(); });
            step([&]() { late->Stop(); });
            step([&]() { transient->Begin(); });
            step([&]() { transient->Stop(); });
            // Every storyboard is stopped now, so the test can wait for idle while the released one is destroyed.
            RunOnUIThread([&]()
            {
                transient = nullptr;
                untraced = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
            secondSession = session.StopAndCollect();
        }
        LOG_OUTPUT(L"Second tracing session:");
        LogEvents(secondSession);

        // The tracked storyboard keeps its id, and the run begun while tracing was off is counted, so the runs stay distinct.
        const auto trackedSecond = EventsNamed(secondSession, c_trackedName);
        VERIFY_ARE_EQUAL(trackedId, VerifySingleIdentity(trackedSecond));
        const size_t trackedBegin = FindOperation(trackedSecond, L"BeginRequested");
        VERIFY_IS_LESS_THAN(trackedBegin, trackedSecond.size());
        VERIFY_ARE_EQUAL(firstRun + 3, trackedSecond[trackedBegin].runId, L"The run begun while tracing was off is counted.");

        // The late storyboard was never traced before, so its first traced Begin is its first run, although it ran twice before.
        const auto lateSecond = EventsNamed(secondSession, c_lateName);
        const uint64_t lateId = VerifySingleIdentity(lateSecond);
        VERIFY_ARE_NOT_EQUAL(trackedId, lateId, L"Each storyboard has its own id.");
        const size_t lateBegin = FindOperation(lateSecond, L"BeginRequested");
        VERIFY_IS_LESS_THAN(lateBegin, lateSecond.size());
        VERIFY_ARE_EQUAL(firstRun, lateSecond[lateBegin].runId, L"A storyboard begun only while tracing was off starts at the first run.");

        // A traced storyboard that is released reports Destroyed with its id, after its other events and without a name.
        const auto transientEvents = EventsNamed(secondSession, c_transientName);
        const uint64_t transientId = VerifySingleIdentity(transientEvents);
        VERIFY_IS_TRUE(transientId != trackedId && transientId != lateId);
        size_t transientStop = secondSession.size();
        size_t destroyedCount = 0;
        for (size_t i = 0; i < secondSession.size(); ++i)
        {
            const auto& e = secondSession[i];
            if (e.storyboardId == transientId && e.operation == L"StopRequested")
            {
                transientStop = i;
            }
            else if (e.storyboardId == transientId && e.operation == L"Destroyed")
            {
                ++destroyedCount;
                VERIFY_IS_LESS_THAN(transientStop, i, L"Destroyed is reported after the storyboard was stopped.");
                VERIFY_ARE_EQUAL(std::wstring(L"Destroyed"), e.state);
                VERIFY_IS_TRUE(e.storyboardName.empty(), L"A destroyed storyboard reports no name.");
            }
            else if (e.operation == L"Destroyed")
            {
                // The untraced storyboard was released in this session too, but a storyboard that never reported an
                // event reports no Destroyed either; the tracked and late storyboards are still alive.
                VERIFY_FAIL(L"Only the released traced storyboard reports Destroyed.");
            }
        }
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(destroyedCount), L"The released storyboard reports Destroyed once.");
    }

} } } } } } }
