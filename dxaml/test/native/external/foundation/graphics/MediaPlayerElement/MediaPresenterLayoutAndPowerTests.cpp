// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "MediaPresenterLayoutAndPowerTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include "TestCleanupWrapper.h"
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include "SyntheticVideoTestHelpers.h"
#include <DisableErrorReportingScopeGuard.h>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        namespace
        {
            namespace wmpb = ::Windows::Media::Playback;
            using namespace SyntheticVideo;

            // Natural size of the synthetic video: a 2:1 aspect ratio, so a swapped width/height computation is visible.
            const unsigned int c_videoWidth = 128;
            const unsigned int c_videoHeight = 64;

            // Releases the XAML and media objects of a test on the UI thread (also on failure paths).
            struct PresenterScene
            {
                xaml_controls::Grid^ root = nullptr;
                xaml_controls::StackPanel^ panel = nullptr;
                xaml_controls::MediaPlayerElement^ mpe = nullptr;
                xaml_controls::MediaPlayerPresenter^ presenter = nullptr;
                wmpb::MediaPlayer^ player = nullptr;

                ~PresenterScene()
                {
                    try
                    {
                        RunOnUIThread([this]()
                        {
                            if (presenter != nullptr)
                            {
                                presenter->IsFullWindow = false;
                            }
                            if (player != nullptr)
                            {
                                try
                                {
                                    player->Pause();
                                }
                                catch (Platform::Exception^)
                                {
                                    WEX::Logging::Log::Warning(L"Failed to pause the player");
                                }
                            }
                            presenter = nullptr;
                            mpe = nullptr;
                            panel = nullptr;
                            root = nullptr;
                            player = nullptr;
                        });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to release the media presenter scene on the UI thread");
                    }
                }
            };

            void VerifyDesiredSize(xaml::UIElement^ element, float expectedWidth, float expectedHeight, const wchar_t* what)
            {
                const wf::Size desired = element->DesiredSize;
                VERIFY_IS_TRUE(desired.Width == expectedWidth && desired.Height == expectedHeight,
                    WEX::Common::String().Format(L"%s: expected desired size %.1fx%.1f, actual %.1fx%.1f", what, expectedWidth, expectedHeight, desired.Width, desired.Height));
            }

            // The system execution state (CallNtPowerInformation(SystemExecutionState)) reflects the display and system
            // power requests of all processes; it does not need an elevated process.
            ULONG ReadSystemExecutionState()
            {
                using CallNtPowerInformationFunction = LONG (WINAPI*)(int, PVOID, ULONG, PVOID, ULONG);
                static const HMODULE powrprof = ::LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                VERIFY_IS_NOT_NULL(powrprof, L"powrprof.dll loads");
                const auto callNtPowerInformation = reinterpret_cast<CallNtPowerInformationFunction>(::GetProcAddress(powrprof, "CallNtPowerInformation"));
                VERIFY_IS_NOT_NULL(callNtPowerInformation, L"CallNtPowerInformation is exported");
                const int systemExecutionState = 16; // POWER_INFORMATION_LEVEL::SystemExecutionState
                ULONG state = 0;
                VERIFY_ARE_EQUAL(0L /*STATUS_SUCCESS*/, callNtPowerInformation(systemExecutionState, nullptr, 0, &state, sizeof(state)), L"The system execution state can be read");
                return state;
            }

            const ULONG c_displayAndSystemRequired = ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED;

            const std::chrono::milliseconds c_powerRequestTimeout(5000);

            // Time given to the presenter to react to a playback state notification before a check that expects the request
            // to stay unchanged (the notification reaches the UI thread asynchronously, so the flags would still match a
            // request that is about to be released).
            const std::chrono::milliseconds c_powerSettleTime(1000);

            void SettleBeforeUnchangedPowerCheck()
            {
                std::this_thread::sleep_for(c_powerSettleTime);
                TestServices::WindowHelper->WaitForIdle();
            }

            // Verifies the flags of 'observedFlags' (those not already held by other processes at the start): all set or
            // all clear. The presenter updates its request from playback state notifications that reach the UI thread
            // asynchronously, and other processes (system services) can hold a flag briefly, so the expected state is
            // awaited (bounded) before the final read. A presenter that wrongly holds (or fails to take) its request keeps
            // that state, so it still fails at the timeout. (No WaitForIdle: some checks run while XAML is suspended.)
            void VerifyPowerFlags(ULONG observedFlags, bool expected, const wchar_t* what)
            {
                const ULONG expectedFlags = expected ? observedFlags : 0UL;
                RunOnUIThread([]() {});
                WaitForCondition([&]() { return (ReadSystemExecutionState() & observedFlags) == expectedFlags; }, c_powerRequestTimeout);
                const ULONG state = ReadSystemExecutionState();
                VERIFY_ARE_EQUAL(expectedFlags, state & observedFlags,
                    WEX::Common::String().Format(L"%s: observed required flags 0x%08X (execution state 0x%08X)", what, observedFlags, state));
            }

            // Flags of c_displayAndSystemRequired that no other process holds at the start of a test (only those can show
            // the presenter's request). Logs the baseline.
            ULONG GetObservablePowerFlags()
            {
                const ULONG baseline = ReadSystemExecutionState();
                LOG_OUTPUT(L"Baseline execution state 0x%08X: display required %s, system required %s before the test",
                    baseline, (baseline & ES_DISPLAY_REQUIRED) ? L"already held" : L"clear", (baseline & ES_SYSTEM_REQUIRED) ? L"already held" : L"clear");
                return c_displayAndSystemRequired & ~baseline;
            }

            // A looping 128x64 video in a standalone MediaPlayerPresenter (top-left aligned, no explicit size), opened and
            // paused. With a 'stall', the video holds back one sample (see SampleStall); bufferTimeHns is the source's
            // BufferTime (see CreateNv12Source).
            void CreateStandalonePresenter(PresenterScene& scene, std::shared_ptr<SampleStall> stall = nullptr, INT64 bufferTimeHns = 0)
            {
                TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);
                RunOnUIThread([&]()
                {
                    scene.root = ref new xaml_controls::Grid();
                    scene.player = ref new wmpb::MediaPlayer();
                    scene.player->AutoPlay = false;
                    scene.player->IsLoopingEnabled = true;
                    scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                    scene.presenter->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                    scene.presenter->VerticalAlignment = xaml::VerticalAlignment::Top;
                    scene.presenter->MediaPlayer = scene.player;
                    scene.root->Children->Append(scene.presenter);
                    TestServices::WindowHelper->WindowContent = scene.root;
                });
                TestServices::WindowHelper->WaitForIdle();
                OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond, stall, bufferTimeHns); });
                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(c_videoWidth, scene.player->PlaybackSession->NaturalVideoWidth, L"Precondition: natural video width");
                    VERIFY_ARE_EQUAL(c_videoHeight, scene.player->PlaybackSession->NaturalVideoHeight, L"Precondition: natural video height");
                });
            }
        }

        bool MediaPresenterLayoutAndPowerTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool MediaPresenterLayoutAndPowerTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool MediaPresenterLayoutAndPowerTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        //------------------------------------------------------------------------
        // Test case: the presenter infers a missing dimension from the natural video size
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::PresenterMeasureInfersMissingDimensionFromVideo()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;
            // Scale 1 so that the layout-rounded sizes are exact in DIPs.
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                // Grid -> vertical StackPanel (infinite available height) -> 'panel' -> element.
                scene.root = ref new xaml_controls::Grid();
                auto outerPanel = ref new xaml_controls::StackPanel();
                outerPanel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                outerPanel->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.panel = ref new xaml_controls::StackPanel();
                scene.panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene.panel->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;
                scene.mpe = ref new xaml_controls::MediaPlayerElement();
                scene.mpe->AreTransportControlsEnabled = false;
                scene.mpe->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene.mpe->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.mpe->SetMediaPlayer(scene.player);
                scene.mpe->Width = 200;
                scene.panel->Children->Append(scene.mpe);
                outerPanel->Children->Append(scene.panel);
                scene.root->Children->Append(outerPanel);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                scene.presenter = TreeHelper::GetVisualChildByType<xaml_controls::MediaPlayerPresenter>(scene.mpe);
                VERIFY_IS_NOT_NULL(scene.presenter, L"Precondition: the element template has a MediaPlayerPresenter");
                LOG_OUTPUT(L"Only Width=200, no media yet: the inferred height is 0.");
                VerifyDesiredSize(scene.presenter, 200.0f, 0.0f, L"Width only, natural size 0x0");
            });

            OpenAndWait(scene.player, [&]() { scene.mpe->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            // The presenter learns the natural video size from a media notification that reaches the UI thread
            // asynchronously; wait (bounded) until it has re-measured with a non-zero height, then check exact sizes.
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return scene.presenter->DesiredSize.Height != 0.0f; }, c_mediaTimeout),
                L"Precondition: the presenter re-measures after the media opened");
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(c_videoWidth, scene.player->PlaybackSession->NaturalVideoWidth, L"Precondition: natural video width");
                VERIFY_ARE_EQUAL(c_videoHeight, scene.player->PlaybackSession->NaturalVideoHeight, L"Precondition: natural video height");

                LOG_OUTPUT(L"Only Width=200 with a 128x64 video: height = 200 * 64 / 128.");
                VerifyDesiredSize(scene.presenter, 200.0f, 100.0f, L"Width only");
                VERIFY_ARE_EQUAL(200.0, scene.mpe->ActualWidth, L"Element width");
                VERIFY_ARE_EQUAL(100.0, scene.mpe->ActualHeight, L"Element height follows the inferred presenter height");

                LOG_OUTPUT(L"Only Height=50: width = 50 * 128 / 64.");
                scene.mpe->ClearValue(xaml::FrameworkElement::WidthProperty);
                scene.mpe->Height = 50;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyDesiredSize(scene.presenter, 100.0f, 50.0f, L"Height only");
                VERIFY_ARE_EQUAL(100.0, scene.mpe->ActualWidth, L"Element width follows the inferred presenter width");

                LOG_OUTPUT(L"No explicit size and Stretch=None: the natural video size.");
                scene.mpe->ClearValue(xaml::FrameworkElement::HeightProperty);
                scene.mpe->Stretch = xaml_media::Stretch::None;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(xaml_media::Stretch::None, scene.presenter->Stretch, L"Precondition: the element forwards Stretch to its presenter");
                VerifyDesiredSize(scene.presenter, 128.0f, 64.0f, L"Stretch None, no explicit size");

                LOG_OUTPUT(L"Stretch=Uniform, no explicit size, in a vertical StackPanel of width 200 (infinite height): height = 200 * 64 / 128.");
                scene.mpe->Stretch = xaml_media::Stretch::Uniform;
                scene.panel->Width = 200;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyDesiredSize(scene.presenter, 200.0f, 100.0f, L"Finite width, infinite height");
                VERIFY_ARE_EQUAL(200.0, scene.mpe->ActualWidth, L"Element width is the available width");
                VERIFY_ARE_EQUAL(100.0, scene.mpe->ActualHeight, L"Element height follows the inferred presenter height");

                LOG_OUTPUT(L"A horizontal StackPanel without a size inside the vertical one (both dimensions infinite): the natural video size.");
                scene.panel->ClearValue(xaml::FrameworkElement::WidthProperty);
                scene.panel->Orientation = xaml_controls::Orientation::Horizontal;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyDesiredSize(scene.presenter, 128.0f, 64.0f, L"Both dimensions infinite");

                LOG_OUTPUT(L"The horizontal StackPanel with height 80 (infinite width): width = 80 * 128 / 64.");
                scene.panel->Height = 80;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyDesiredSize(scene.presenter, 160.0f, 80.0f, L"Infinite width, finite height");
                VERIFY_ARE_EQUAL(160.0, scene.mpe->ActualWidth, L"Element width follows the inferred presenter width");
                VERIFY_ARE_EQUAL(80.0, scene.mpe->ActualHeight, L"Element height is the available height");

                // An explicit 0 is an explicit size: the element constrains its presenter to 0 x 80 (finite in both
                // dimensions), and the presenter uses width 0 and infers the height 0 instead of filling the 80.
                LOG_OUTPUT(L"Only Width=0, in the horizontal StackPanel of height 80: 0x0.");
                scene.mpe->Width = 0;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyDesiredSize(scene.presenter, 0.0f, 0.0f, L"Width 0 only");

                LOG_OUTPUT(L"Only Height=0, in a vertical StackPanel of width 300: 0x0.");
                scene.mpe->ClearValue(xaml::FrameworkElement::WidthProperty);
                scene.mpe->Height = 0;
                scene.panel->ClearValue(xaml::FrameworkElement::HeightProperty);
                scene.panel->Orientation = xaml_controls::Orientation::Vertical;
                scene.panel->Width = 300;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // The element constrains its presenter to 300 x 0; the presenter uses height 0 and infers the width 0
                // instead of filling the 300.
                VerifyDesiredSize(scene.presenter, 0.0f, 0.0f, L"Height 0 only");

                LOG_OUTPUT(L"Height=0 cleared again: the presenter fills the width 300 and infers the height 150.");
                scene.mpe->ClearValue(xaml::FrameworkElement::HeightProperty);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyDesiredSize(scene.presenter, 300.0f, 150.0f, L"Finite width 300, infinite height, after the explicit 0 was cleared");
            });
        }

        //------------------------------------------------------------------------
        // Test case: measuring a standalone presenter with one or both available dimensions infinite
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::StandalonePresenterMeasureFillsFiniteDimensionAndInfersOther()
        {
            TestCleanupWrapper cleanup;
            // A desired size that is not finite makes Measure fail (E_UNEXPECTED); keep such a failure assertable.
            DisableErrorReportingScopeGuard disableErrorReporting;
            auto clearLayoutException = wil::scope_exit([]()
            {
                try
                {
                    TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to clear the last layout exception element");
                }
            });
            PresenterScene scene;
            // In the window the presenter gets a finite 600x400 constraint; the cases below measure it directly.
            CreateStandalonePresenter(scene);

            xaml_media::Stretch stretch = xaml_media::Stretch::None;
            RunOnUIThread([&]() { stretch = scene.presenter->Stretch; });
            VERIFY_ARE_EQUAL(xaml_media::Stretch::Uniform, stretch, L"Precondition: a presenter stretches Uniform by default");

            const float infinity = std::numeric_limits<float>::infinity();
            struct Case
            {
                float availableWidth;
                float availableHeight;
                float expectedWidth;
                float expectedHeight;
                const wchar_t* what;
            };
            const Case cases[] =
            {
                { 200.0f, infinity, 200.0f, 100.0f, L"Finite width 200, infinite height: fills the width, height = 200 * 64 / 128" },
                { infinity, 80.0f, 160.0f, 80.0f, L"Infinite width, finite height 80: fills the height, width = 80 * 128 / 64" },
                { infinity, infinity, 128.0f, 64.0f, L"Both infinite: the natural video size" },
                { 300.0f, 100.0f, 300.0f, 100.0f, L"Both finite: the available size" },
            };
            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"%s", testCase.what);
                HRESULT measureHr = E_FAIL;
                wf::Size desired = {};
                RunOnUIThread([&]()
                {
                    try
                    {
                        scene.presenter->Measure(wf::Size(testCase.availableWidth, testCase.availableHeight));
                        measureHr = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        measureHr = e->HResult;
                    }
                    desired = scene.presenter->DesiredSize;
                });
                VERIFY_ARE_EQUAL(S_OK, measureHr, WEX::Common::String().Format(L"%s: Measure succeeds (the desired size is finite)", testCase.what));
                VERIFY_IS_TRUE(desired.Width == testCase.expectedWidth && desired.Height == testCase.expectedHeight,
                    WEX::Common::String().Format(L"%s: expected desired size %.1fx%.1f, actual %.1fx%.1f", testCase.what, testCase.expectedWidth, testCase.expectedHeight, desired.Width, desired.Height));
            }
        }

        //------------------------------------------------------------------------
        // Test case: full-window playback power request across suspend and resume
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::FullWindowPlaybackPowerRequestFollowsSuspendAndResume()
        {
            TestCleanupWrapper cleanup;

            // Flags already held by another process cannot show the presenter's request; observe only the others.
            const ULONG observedFlags = GetObservablePowerFlags();
            if (observedFlags == 0)
            {
                WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Other processes already hold both the display and the system required flags; the presenter's request cannot be observed.");
                return;
            }

            PresenterScene scene;
            CreateStandalonePresenter(scene);

            bool suspended = false;
            auto resumeOnExit = wil::scope_exit([&]()
            {
                if (suspended)
                {
                    try
                    {
                        TestServices::WindowHelper->TriggerResume();
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to resume XAML");
                    }
                }
            });

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Playing, [&]() { scene.player->Play(); });
            VerifyPowerFlags(observedFlags, false, L"Playing, not full window");

            RunOnUIThread([&]() { scene.presenter->IsFullWindow = true; });
            VerifyPowerFlags(observedFlags, true, L"Playing in full window");

            LOG_OUTPUT(L"Suspend: the presenter releases the request.");
            TestServices::WindowHelper->TriggerSuspend(false /*isTriggeredByResourceTimer*/, true /*allowOfferResources*/);
            suspended = true;
            VerifyPowerFlags(observedFlags, false, L"Suspended");

            LOG_OUTPUT(L"Low memory does not change it.");
            TestServices::WindowHelper->TriggerLowMemory();
            VerifyPowerFlags(observedFlags, false, L"Suspended after a low memory notification");

            LOG_OUTPUT(L"Resume: the presenter takes the request again.");
            TestServices::WindowHelper->TriggerResume();
            suspended = false;
            VerifyPowerFlags(observedFlags, true, L"Resumed");

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Paused, [&]() { scene.player->Pause(); });
            VerifyPowerFlags(observedFlags, false, L"Paused in full window");

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Playing, [&]() { scene.player->Play(); });
            VerifyPowerFlags(observedFlags, true, L"Playing again in full window");

            RunOnUIThread([&]() { scene.presenter->IsFullWindow = false; });
            VerifyPowerFlags(observedFlags, false, L"Left full window");

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Paused, [&]() { scene.player->Pause(); });
        }

        //------------------------------------------------------------------------
        // Test case: full-window power request through a buffering stall
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::FullWindowPowerRequestIsHeldThroughBufferingStall()
        {
            TestCleanupWrapper cleanup;

            const ULONG observedFlags = GetObservablePowerFlags();
            if (observedFlags == 0)
            {
                WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Other processes already hold both the display and the system required flags; the presenter's request cannot be observed.");
                return;
            }

            // The source holds back the sample at 1 s until the test releases it.
            const INT64 stallAtMs = 1000;
            auto stall = std::make_shared<SampleStall>(stallAtMs * c_hnsPerMs);
            struct BufferingEvents
            {
                std::atomic<int> started{ 0 };
                std::atomic<int> ended{ 0 };
            };
            auto buffering = std::make_shared<BufferingEvents>();
            PresenterScene scene;
            auto bufferingStarted = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, BufferingStarted);
            auto bufferingEnded = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, BufferingEnded);
            // Declared after the scene and the registrations, so it runs first: the player is never released while the
            // source still holds a sample request.
            auto releaseStall = wil::scope_exit([stall]()
            {
                try
                {
                    stall->Release();
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the held sample");
                }
            });
            CreateStandalonePresenter(scene, stall);

            RunOnUIThread([&]()
            {
                scene.presenter->IsFullWindow = true;
                bufferingStarted.Attach(
                    scene.player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([buffering](wmpb::MediaPlaybackSession^, Platform::Object^)
                {
                    ++buffering->started;
                }));
                bufferingEnded.Attach(
                    scene.player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([buffering](wmpb::MediaPlaybackSession^, Platform::Object^)
                {
                    ++buffering->ended;
                }));
            });

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Playing, [&]() { scene.player->Play(); });
            VerifyPowerFlags(observedFlags, true, L"Playing in full window");

            LOG_OUTPUT(L"The source holds back the sample at %lld ms: playback stalls in the buffering state.", stallAtMs);
            VERIFY_IS_TRUE(stall->held.WaitForNoThrow(c_mediaTimeout), L"Precondition: the player requested the held-back sample");
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Buffering; }, c_mediaTimeout),
                L"Precondition: the playback session is buffering");
            VERIFY_IS_TRUE(WaitForCondition([&]() { return buffering->started.load() > 0; }, c_mediaTimeout), L"Precondition: the playback session raised BufferingStarted");
            // Still buffering here, so every BufferingEnded counted so far belongs to an earlier buffering phase.
            const int endedBeforeRelease = buffering->ended.load();
            SettleBeforeUnchangedPowerCheck();
            VerifyPowerFlags(observedFlags, true, L"Buffering in full window (a stall keeps the request)");

            LOG_OUTPUT(L"Provide the sample: buffering ends and playback continues past the stall.");
            stall->Release();
            VERIFY_IS_TRUE(WaitForCondition([&]() { return buffering->ended.load() > endedBeforeRelease; }, c_mediaTimeout), L"The playback session raised BufferingEnded after the sample was provided");
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Playing &&
                    scene.player->PlaybackSession->Position.Duration > (stallAtMs + 200) * c_hnsPerMs;
            }, c_mediaTimeout), L"Playback continues past the stall position");
            SettleBeforeUnchangedPowerCheck();
            VerifyPowerFlags(observedFlags, true, L"Playing in full window after the stall");

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Paused, [&]() { scene.player->Pause(); });
            VerifyPowerFlags(observedFlags, false, L"Paused in full window");
        }

        //------------------------------------------------------------------------
        // Test case: full-window power request while the source withholds a sample and buffers (all OS versions)
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::FullWindowPowerRequestIsHeldWhileSampleIsWithheld()
        {
            TestCleanupWrapper cleanup;

            const ULONG observedFlags = GetObservablePowerFlags();
            if (observedFlags == 0)
            {
                WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Other processes already hold both the display and the system required flags; the presenter's request cannot be observed.");
                return;
            }

            // The source holds back the sample at 1 s until the test releases it. A nonzero BufferTime makes the source
            // buffer by itself on every OS version: Windows 11 24H2 and later buffer when the held sample starves the
            // stream, earlier versions rebuffer when it is provided. Either way the playback session raises
            // BufferingStarted and BufferingEnded around the withheld sample.
            const INT64 stallAtMs = 1000;
            const INT64 bufferTimeMs = 500;
            auto stall = std::make_shared<SampleStall>(stallAtMs * c_hnsPerMs);
            struct BufferingEvents
            {
                std::atomic<int> started{ 0 };
                std::atomic<int> ended{ 0 };
            };
            auto buffering = std::make_shared<BufferingEvents>();
            PresenterScene scene;
            auto bufferingStarted = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, BufferingStarted);
            auto bufferingEnded = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, BufferingEnded);
            // Declared after the scene and the registrations, so it runs first: the player is never released while the
            // source still holds a sample request.
            auto releaseStall = wil::scope_exit([stall]()
            {
                try
                {
                    stall->Release();
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the held sample");
                }
            });
            CreateStandalonePresenter(scene, stall, bufferTimeMs * c_hnsPerMs);

            RunOnUIThread([&]()
            {
                scene.presenter->IsFullWindow = true;
                bufferingStarted.Attach(
                    scene.player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([buffering](wmpb::MediaPlaybackSession^, Platform::Object^)
                {
                    ++buffering->started;
                }));
                bufferingEnded.Attach(
                    scene.player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([buffering](wmpb::MediaPlaybackSession^, Platform::Object^)
                {
                    ++buffering->ended;
                }));
            });

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Playing, [&]() { scene.player->Play(); });
            VerifyPowerFlags(observedFlags, true, L"Playing in full window");

            LOG_OUTPUT(L"The source holds back the sample at %lld ms.", stallAtMs);
            VERIFY_IS_TRUE(stall->held.WaitForNoThrow(c_mediaTimeout), L"Precondition: the player requested the held-back sample");
            SettleBeforeUnchangedPowerCheck();
            // Windows 11 24H2 and later report Buffering while the sample is withheld; earlier versions keep reporting
            // Playing. The presenter keeps its request in both states.
            wmpb::MediaPlaybackState stateWhileWithheld = wmpb::MediaPlaybackState::None;
            RunOnUIThread([&]() { stateWhileWithheld = scene.player->PlaybackSession->PlaybackState; });
            LOG_OUTPUT(L"While the sample is withheld: playback state %d, BufferingStarted %d, BufferingEnded %d",
                static_cast<int>(stateWhileWithheld), buffering->started.load(), buffering->ended.load());
            VERIFY_IS_TRUE(stateWhileWithheld == wmpb::MediaPlaybackState::Playing || stateWhileWithheld == wmpb::MediaPlaybackState::Buffering,
                L"Precondition: the playback session is playing or buffering while the sample is withheld");
            VerifyPowerFlags(observedFlags, true, L"Sample withheld in full window");
            const int endedBeforeRelease = buffering->ended.load();

            LOG_OUTPUT(L"Provide the sample: the source finishes buffering and playback continues past it.");
            stall->Release();
            VERIFY_IS_TRUE(WaitForCondition([&]() { return buffering->ended.load() > endedBeforeRelease; }, c_mediaTimeout),
                L"The playback session raised BufferingEnded after the sample was provided");
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Playing &&
                    scene.player->PlaybackSession->Position.Duration > (stallAtMs + 200) * c_hnsPerMs;
            }, c_mediaTimeout), L"Playback continues past the withheld sample");
            LOG_OUTPUT(L"After the withheld sample: BufferingStarted %d, BufferingEnded %d", buffering->started.load(), buffering->ended.load());
            SettleBeforeUnchangedPowerCheck();
            VerifyPowerFlags(observedFlags, true, L"Playing in full window after buffering ended");

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Paused, [&]() { scene.player->Pause(); });
            VerifyPowerFlags(observedFlags, false, L"Paused in full window");
        }

        namespace
        {
            bool RectMatches(const wf::Rect& actual, const wf::Rect& expected)
            {
                return std::abs(actual.X - expected.X) < 1e-4f &&
                    std::abs(actual.Y - expected.Y) < 1e-4f &&
                    std::abs(actual.Width - expected.Width) < 1e-4f &&
                    std::abs(actual.Height - expected.Height) < 1e-4f;
            }

            void WaitForSessionSourceRect(
                std::function<wmpb::MediaPlaybackSession^()> getSession,
                const wf::Rect& expected,
                const wchar_t* what,
                bool tickEachPoll = false)
            {
                wf::Rect actual{};
                const bool matched = WaitForCondition([&]()
                {
                    if (tickEachPoll)
                    {
                        TestServices::WindowHelper->SynchronouslyTickUIThread(1);
                    }
                    bool ok = false;
                    RunOnUIThread([&]()
                    {
                        actual = getSession()->NormalizedSourceRect;
                        ok = RectMatches(actual, expected);
                    });
                    return ok;
                }, c_mediaTimeout);
                VERIFY_IS_TRUE(matched, WEX::Common::String().Format(
                    L"%s: expected NormalizedSourceRect (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                    what,
                    expected.X, expected.Y, expected.Width, expected.Height,
                    actual.X, actual.Y, actual.Width, actual.Height));
            }
        }

        //------------------------------------------------------------------------
        // Test case: presenter preserves a caller's NormalizedSourceRect before open
        // and still resets its own UniformToFill crop
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::NormalizedSourceRectPreservedBeforeOpenAndResetAfterUniformToFill()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect zoomRect(0.25f, 0.25f, 0.75f, 0.75f);
            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect croppedRect(0.25f, 0.0f, 0.5f, 1.0f);

            auto waitForSourceRect = [&](const wf::Rect& expected, const wchar_t* what)
            {
                WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, expected, what);
            };

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;
                scene.player->PlaybackSession->NormalizedSourceRect = zoomRect;

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::Uniform;
                scene.presenter->MediaPlayer = scene.player;

                scene.root->Children->Append(scene.presenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Open a 128x64 video under Stretch=Uniform after setting NormalizedSourceRect.");
            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: first video is paused with natural size 128x64");
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);

            wf::Rect actualAfterOpen{};
            RunOnUIThread([&]() { actualAfterOpen = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(actualAfterOpen, zoomRect), WEX::Common::String().Format(
                L"Stretch=Uniform preserves caller NormalizedSourceRect on first presentation: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                zoomRect.X, zoomRect.Y, zoomRect.Width, zoomRect.Height,
                actualAfterOpen.X, actualAfterOpen.Y, actualAfterOpen.Width, actualAfterOpen.Height));

            LOG_OUTPUT(L"Switch to Stretch=UniformToFill: 128x64 video in 64x64 presenter crops horizontally.");
            RunOnUIThread([&]() { scene.presenter->Stretch = xaml_media::Stretch::UniformToFill; });
            TestServices::WindowHelper->WaitForIdle();
            waitForSourceRect(croppedRect, L"UniformToFill crops 128x64 video in 64x64 presenter");

            LOG_OUTPUT(L"Switch back to Stretch=Uniform: presenter resets its UniformToFill crop to full frame.");
            RunOnUIThread([&]() { scene.presenter->Stretch = xaml_media::Stretch::Uniform; });
            TestServices::WindowHelper->WaitForIdle();
            waitForSourceRect(fullRect, L"Switching UniformToFill back to Uniform resets NormalizedSourceRect");

            LOG_OUTPUT(L"Re-apply UniformToFill and switch Source on the same MediaPlayer to a 64x64 video.");
            RunOnUIThread([&]() { scene.presenter->Stretch = xaml_media::Stretch::UniformToFill; });
            TestServices::WindowHelper->WaitForIdle();
            waitForSourceRect(croppedRect, L"UniformToFill re-crops 128x64 video");

            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoHeight, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoHeight &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: second video is paused with natural size 64x64");
            TestServices::WindowHelper->WaitForIdle();
            waitForSourceRect(fullRect, L"Switching Source on the same MediaPlayer to an uncropped 64x64 video resets prior UniformToFill crop");
        }

        //------------------------------------------------------------------------
        // Test case: moving a loaded MediaPlayer from a UniformToFill presenter to
        // a Uniform presenter restores only a crop the old presenter still owns
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::MovingLoadedPlayerBetweenPresentersRestoresOnlyOwnedCrop()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect croppedRect(0.25f, 0.0f, 0.5f, 1.0f);
            const wf::Rect callerZoomRect(0.25f, 0.25f, 0.75f, 0.75f);

            xaml_controls::MediaPlayerPresenter^ uniformPresenter = nullptr;
            auto clearUniformPresenter = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (uniformPresenter != nullptr)
                        {
                            uniformPresenter->MediaPlayer = nullptr;
                            uniformPresenter = nullptr;
                        }
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to clear uniformPresenter on teardown");
                }
            });

            auto waitForMainRect = [&](const wf::Rect& expected, const wchar_t* what)
            {
                WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, expected, what, true /*tickEachPoll*/);
            };

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::UniformToFill;
                scene.presenter->MediaPlayer = scene.player;

                uniformPresenter = ref new xaml_controls::MediaPlayerPresenter();
                uniformPresenter->Width = static_cast<double>(c_videoHeight);
                uniformPresenter->Height = static_cast<double>(c_videoHeight);
                uniformPresenter->Stretch = xaml_media::Stretch::Uniform;

                scene.root->Children->Append(scene.presenter);
                scene.root->Children->Append(uniformPresenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: 128x64 video is paused");
            waitForMainRect(croppedRect, L"UniformToFill presenter crops 128x64 video");

            LOG_OUTPUT(L"Move loaded player from UniformToFill presenter to Uniform presenter (detach then attach).");
            RunOnUIThread([&]()
            {
                scene.presenter->MediaPlayer = nullptr;
                uniformPresenter->MediaPlayer = scene.player;
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);
            waitForMainRect(fullRect, L"Detaching UniformToFill presenter restores owned crop to full frame for Uniform presenter");

            LOG_OUTPUT(L"Re-attach to UniformToFill presenter, override NormalizedSourceRect as caller, then move to Uniform presenter.");
            RunOnUIThread([&]()
            {
                uniformPresenter->MediaPlayer = nullptr;
                scene.presenter->MediaPlayer = scene.player;
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(croppedRect, L"Re-attaching to UniformToFill presenter re-applies crop");

            RunOnUIThread([&]()
            {
                scene.player->PlaybackSession->NormalizedSourceRect = callerZoomRect;
                scene.presenter->MediaPlayer = nullptr;
                uniformPresenter->MediaPlayer = scene.player;
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);

            wf::Rect actualCallerRect{};
            RunOnUIThread([&]() { actualCallerRect = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(actualCallerRect, callerZoomRect), WEX::Common::String().Format(
                L"Detaching UniformToFill presenter does not overwrite a caller-owned NormalizedSourceRect: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                callerZoomRect.X, callerZoomRect.Y, callerZoomRect.Width, callerZoomRect.Height,
                actualCallerRect.X, actualCallerRect.Y, actualCallerRect.Width, actualCallerRect.Height));

            LOG_OUTPUT(L"Move loaded player with overlapping attach (Uniform attach before UniformToFill detach).");
            RunOnUIThread([&]()
            {
                uniformPresenter->MediaPlayer = nullptr;
                scene.player->PlaybackSession->NormalizedSourceRect = fullRect;
                scene.presenter->MediaPlayer = scene.player;
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(croppedRect, L"UniformToFill presenter crops before overlapping move");

            RunOnUIThread([&]()
            {
                uniformPresenter->MediaPlayer = scene.player;
                scene.presenter->MediaPlayer = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);
            waitForMainRect(fullRect, L"Overlapping move to Uniform presenter restores old presenter's owned crop");
        }

        //------------------------------------------------------------------------
        // Test case: overlapping handoff between two same-size UniformToFill
        // presenters distinguishes ownership rather than relying on rect equality
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::OverlappingHandoffBetweenSameSizeUniformToFillPresentersPreservesCrop()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect croppedRect(0.25f, 0.0f, 0.5f, 1.0f);

            xaml_controls::MediaPlayerPresenter^ secondPresenter = nullptr;
            auto clearSecondPresenter = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (secondPresenter != nullptr)
                        {
                            secondPresenter->MediaPlayer = nullptr;
                            secondPresenter = nullptr;
                        }
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to clear secondPresenter on teardown");
                }
            });

            auto waitForMainRect = [&](const wf::Rect& expected, const wchar_t* what)
            {
                WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, expected, what, true /*tickEachPoll*/);
            };

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::UniformToFill;
                scene.presenter->MediaPlayer = scene.player;

                secondPresenter = ref new xaml_controls::MediaPlayerPresenter();
                secondPresenter->Width = static_cast<double>(c_videoHeight);
                secondPresenter->Height = static_cast<double>(c_videoHeight);
                secondPresenter->Stretch = xaml_media::Stretch::UniformToFill;

                scene.root->Children->Append(scene.presenter);
                scene.root->Children->Append(secondPresenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: 128x64 video is paused");
            waitForMainRect(croppedRect, L"First UniformToFill presenter crops 128x64 video");

            LOG_OUTPUT(L"Attach loaded player to second same-size UniformToFill presenter before detaching the first.");
            RunOnUIThread([&]() { secondPresenter->MediaPlayer = scene.player; });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);

            LOG_OUTPUT(L"Detach first presenter: second presenter owns the crop, so NormalizedSourceRect must remain cropped immediately and after ticks.");
            wf::Rect rectImmediatelyAfterDetach{};
            RunOnUIThread([&]()
            {
                scene.presenter->MediaPlayer = nullptr;
                rectImmediatelyAfterDetach = scene.player->PlaybackSession->NormalizedSourceRect;
            });
            VERIFY_IS_TRUE(RectMatches(rectImmediatelyAfterDetach, croppedRect), WEX::Common::String().Format(
                L"Detaching old UniformToFill presenter must not clear new presenter's identical crop: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                croppedRect.X, croppedRect.Y, croppedRect.Width, croppedRect.Height,
                rectImmediatelyAfterDetach.X, rectImmediatelyAfterDetach.Y, rectImmediatelyAfterDetach.Width, rectImmediatelyAfterDetach.Height));

            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);
            waitForMainRect(croppedRect, L"Second UniformToFill presenter retains its crop across subsequent ticks");

            LOG_OUTPUT(L"Re-attach first presenter (taking ownership) then detach it while second remains attached: second presenter reapplies its crop.");
            RunOnUIThread([&]() { scene.presenter->MediaPlayer = scene.player; });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(2);

            RunOnUIThread([&]() { scene.presenter->MediaPlayer = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(croppedRect, L"Remaining UniformToFill presenter reapplies crop if the newer owner detaches");

            LOG_OUTPUT(L"Detach the remaining UniformToFill presenter: crop restores to full frame.");
            RunOnUIThread([&]() { secondPresenter->MediaPlayer = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Detaching the final owning UniformToFill presenter restores full frame");
        }

        //------------------------------------------------------------------------
        // Test case: two UniformToFill presenters of different aspect ratios do
        // not fight over NormalizedSourceRect on every frame
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::DifferentAspectRatioUniformToFillPresentersDoNotFightOverCrop()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect squareCropRect(0.25f, 0.0f, 0.5f, 1.0f);   // 64x64 presenter on 128x64 video
            const wf::Rect wideCropRect(0.125f, 0.0f, 0.75f, 1.0f);   // 96x64 presenter on 128x64 video
            const wf::Rect probeRect(0.1f, 0.1f, 0.8f, 0.8f);

            xaml_controls::MediaPlayerPresenter^ widePresenter = nullptr;
            auto clearWidePresenter = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (widePresenter != nullptr)
                        {
                            widePresenter->MediaPlayer = nullptr;
                            widePresenter = nullptr;
                        }
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to clear widePresenter on teardown");
                }
            });

            auto waitForMainRect = [&](const wf::Rect& expected, const wchar_t* what)
            {
                WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, expected, what, true /*tickEachPoll*/);
            };

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::UniformToFill;
                scene.presenter->MediaPlayer = scene.player;

                widePresenter = ref new xaml_controls::MediaPlayerPresenter();
                widePresenter->Width = 96.0;
                widePresenter->Height = static_cast<double>(c_videoHeight);
                widePresenter->Stretch = xaml_media::Stretch::UniformToFill;

                scene.root->Children->Append(scene.presenter);
                scene.root->Children->Append(widePresenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: 128x64 video is paused");
            waitForMainRect(squareCropRect, L"Square 64x64 UniformToFill presenter applies its crop");

            LOG_OUTPUT(L"Attach second 96x64 UniformToFill presenter to the same player.");
            RunOnUIThread([&]() { widePresenter->MediaPlayer = scene.player; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(wideCropRect, L"Wide 96x64 UniformToFill presenter applies its crop");

            LOG_OUTPUT(L"Verify neither presenter rewrites NormalizedSourceRect across UI ticks while widePresenter owns the session.");
            RunOnUIThread([&]() { scene.player->PlaybackSession->NormalizedSourceRect = probeRect; });
            TestServices::WindowHelper->SynchronouslyTickUIThread(5);

            wf::Rect rectAfterProbeTicks{};
            RunOnUIThread([&]() { rectAfterProbeTicks = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(rectAfterProbeTicks, probeRect), WEX::Common::String().Format(
                L"Neither UniformToFill presenter should fight/rewrite NormalizedSourceRect on every tick: expected probe (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                probeRect.X, probeRect.Y, probeRect.Width, probeRect.Height,
                rectAfterProbeTicks.X, rectAfterProbeTicks.Y, rectAfterProbeTicks.Width, rectAfterProbeTicks.Height));

            LOG_OUTPUT(L"Restore widePresenter's crop and transition it to Uniform while square presenter stays live: full frame must persist across ticks.");
            RunOnUIThread([&]()
            {
                scene.player->PlaybackSession->NormalizedSourceRect = wideCropRect;
                widePresenter->Stretch = xaml_media::Stretch::Uniform;
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Transitioning owning widePresenter to Uniform restores full frame");
            TestServices::WindowHelper->SynchronouslyTickUIThread(5);

            wf::Rect rectAfterUniformTicks{};
            RunOnUIThread([&]() { rectAfterUniformTicks = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(rectAfterUniformTicks, fullRect), WEX::Common::String().Format(
                L"Owning presenter transitioned to Uniform retains uncropped ownership across ticks while square presenter stays attached: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                fullRect.X, fullRect.Y, fullRect.Width, fullRect.Height,
                rectAfterUniformTicks.X, rectAfterUniformTicks.Y, rectAfterUniformTicks.Width, rectAfterUniformTicks.Height));

            LOG_OUTPUT(L"Switch widePresenter back to UniformToFill (96x64) then resize it to 128x64 (full-frame under UniformToFill): full frame must persist across ticks.");
            RunOnUIThread([&]() { widePresenter->Stretch = xaml_media::Stretch::UniformToFill; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(wideCropRect, L"widePresenter re-crops to 0.75 width under UniformToFill");

            RunOnUIThread([&]() { widePresenter->Width = static_cast<double>(c_videoWidth); });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Resizing owning UniformToFill presenter to 128x64 restores full frame");
            TestServices::WindowHelper->SynchronouslyTickUIThread(5);

            wf::Rect rectAfterFullResizeTicks{};
            RunOnUIThread([&]() { rectAfterFullResizeTicks = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(rectAfterFullResizeTicks, fullRect), WEX::Common::String().Format(
                L"Owning presenter resized to full-frame UniformToFill retains uncropped ownership across ticks: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                fullRect.X, fullRect.Y, fullRect.Width, fullRect.Height,
                rectAfterFullResizeTicks.X, rectAfterFullResizeTicks.Y, rectAfterFullResizeTicks.Width, rectAfterFullResizeTicks.Height));

            LOG_OUTPUT(L"Detach widePresenter: the remaining square presenter reclaims ownership and applies its crop.");
            RunOnUIThread([&]() { widePresenter->MediaPlayer = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(squareCropRect, L"Remaining square UniformToFill presenter reclaims session and applies its crop after widePresenter detaches");

            RunOnUIThread([&]() { scene.presenter->MediaPlayer = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Detaching final presenter restores full frame");
        }

        //------------------------------------------------------------------------
        // Test case: returning to a cached cropped presenter from another cached
        // cropped presenter reconciles ownership once on live re-entry
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::ReturningToCachedCroppedPresenterTransfersOwnershipAndReappliesCrop()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect squareCropRect(0.25f, 0.0f, 0.5f, 1.0f);   // 64x64 on 128x64 video
            const wf::Rect wideCropRect(0.125f, 0.0f, 0.75f, 1.0f);   // 96x64 on 128x64 video

            xaml_controls::MediaPlayerPresenter^ widePresenter = nullptr;
            xaml_controls::MediaPlayerPresenter^ equalSquarePresenter = nullptr;
            auto clearExtraPresenters = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (widePresenter != nullptr)
                        {
                            widePresenter->MediaPlayer = nullptr;
                            widePresenter = nullptr;
                        }
                        if (equalSquarePresenter != nullptr)
                        {
                            equalSquarePresenter->MediaPlayer = nullptr;
                            equalSquarePresenter = nullptr;
                        }
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to clear extra presenters on teardown");
                }
            });

            auto waitForMainRect = [&](const wf::Rect& expected, const wchar_t* what)
            {
                WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, expected, what, true /*tickEachPoll*/);
            };

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::UniformToFill;
                scene.presenter->MediaPlayer = scene.player;

                widePresenter = ref new xaml_controls::MediaPlayerPresenter();
                widePresenter->Width = 96.0;
                widePresenter->Height = static_cast<double>(c_videoHeight);
                widePresenter->Stretch = xaml_media::Stretch::UniformToFill;

                equalSquarePresenter = ref new xaml_controls::MediaPlayerPresenter();
                equalSquarePresenter->Width = static_cast<double>(c_videoHeight);
                equalSquarePresenter->Height = static_cast<double>(c_videoHeight);
                equalSquarePresenter->Stretch = xaml_media::Stretch::UniformToFill;

                scene.root->Children->Append(scene.presenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: 128x64 video is paused");
            waitForMainRect(squareCropRect, L"Cached Page A (64x64 UniformToFill) applies 0.5 width crop");

            LOG_OUTPUT(L"Navigate from cached Page A (64x64) to cached Page B (96x64), keeping A bound off-tree.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                widePresenter->MediaPlayer = scene.player;
                scene.root->Children->Append(widePresenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(wideCropRect, L"Cached Page B (96x64 UniformToFill) applies 0.75 width crop");

            LOG_OUTPUT(L"Navigate back to cached Page A (64x64), keeping B bound off-tree: A must reapply 0.5 width crop.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                scene.root->Children->Append(scene.presenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(squareCropRect, L"Returning to cached Page A reconciles foreign owner B and reapplies 0.5 width crop");

            LOG_OUTPUT(L"Navigate from cached Page A (64x64) to cached Page C (equal 64x64) and back to A, then detach C.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                equalSquarePresenter->MediaPlayer = scene.player;
                scene.root->Children->Append(equalSquarePresenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);

            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                scene.root->Children->Append(scene.presenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);

            wf::Rect rectAfterDetachingC{};
            RunOnUIThread([&]()
            {
                equalSquarePresenter->MediaPlayer = nullptr;
                rectAfterDetachingC = scene.player->PlaybackSession->NormalizedSourceRect;
            });
            VERIFY_IS_TRUE(RectMatches(rectAfterDetachingC, squareCropRect), WEX::Common::String().Format(
                L"Returning to cached Page A transferred ownership for equal crops so detaching Page C preserves A's crop: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                squareCropRect.X, squareCropRect.Y, squareCropRect.Width, squareCropRect.Height,
                rectAfterDetachingC.X, rectAfterDetachingC.Y, rectAfterDetachingC.Width, rectAfterDetachingC.Height));

            LOG_OUTPUT(L"Detaching A (current owner) restores full frame.");
            RunOnUIThread([&]()
            {
                widePresenter->MediaPlayer = nullptr;
                scene.presenter->MediaPlayer = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Detaching owning Page A restores full frame");
        }

        //------------------------------------------------------------------------
        // Test case: a Uniform presenter resets a stale crop left by a still-attached
        // UniformToFill presenter (e.g. on a cached page), while leaving app rects alone
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::UniformPresenterResetsCropFromStillAttachedUniformToFillPresenter()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect croppedRect(0.25f, 0.0f, 0.5f, 1.0f);
            const wf::Rect callerZoomRect(0.25f, 0.25f, 0.75f, 0.75f);

            xaml_controls::MediaPlayerPresenter^ cachedUniformPresenter = nullptr;
            xaml_controls::MediaPlayerPresenter^ liveUniformPresenter = nullptr;
            auto clearExtraPresenters = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (cachedUniformPresenter != nullptr)
                        {
                            cachedUniformPresenter->MediaPlayer = nullptr;
                            cachedUniformPresenter = nullptr;
                        }
                        if (liveUniformPresenter != nullptr)
                        {
                            liveUniformPresenter->MediaPlayer = nullptr;
                            liveUniformPresenter = nullptr;
                        }
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to clear extra presenters on teardown");
                }
            });

            auto waitForMainRect = [&](const wf::Rect& expected, const wchar_t* what)
            {
                WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, expected, what, true /*tickEachPoll*/);
            };

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::UniformToFill;
                scene.presenter->MediaPlayer = scene.player;

                cachedUniformPresenter = ref new xaml_controls::MediaPlayerPresenter();
                cachedUniformPresenter->Width = static_cast<double>(c_videoHeight);
                cachedUniformPresenter->Height = static_cast<double>(c_videoHeight);
                cachedUniformPresenter->Stretch = xaml_media::Stretch::Uniform;

                liveUniformPresenter = ref new xaml_controls::MediaPlayerPresenter();
                liveUniformPresenter->Width = static_cast<double>(c_videoHeight);
                liveUniformPresenter->Height = static_cast<double>(c_videoHeight);
                liveUniformPresenter->Stretch = xaml_media::Stretch::Uniform;

                scene.root->Children->Append(scene.presenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: 128x64 video is paused");
            waitForMainRect(croppedRect, L"Page 1 UniformToFill presenter crops 128x64 video");

            LOG_OUTPUT(L"Navigate away from cached Page 1 (leave tree while still holding player) to Page 2 Uniform presenter.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                cachedUniformPresenter->MediaPlayer = scene.player;
                scene.root->Children->Append(cachedUniformPresenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Page 2 Uniform presenter resets crop left by off-tree UniformToFill presenter");

            LOG_OUTPUT(L"Navigate back to cached Page 1 UniformToFill presenter: crop is reapplied.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                scene.root->Children->Append(scene.presenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(croppedRect, L"Returning to cached UniformToFill presenter reapplies its crop");

            LOG_OUTPUT(L"Navigate to cached Page 2 after app sets its own zoom rect: Uniform presenter leaves app rect alone.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                scene.player->PlaybackSession->NormalizedSourceRect = callerZoomRect;
                scene.root->Children->Append(cachedUniformPresenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);

            wf::Rect actualAppRect{};
            RunOnUIThread([&]() { actualAppRect = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(actualAppRect, callerZoomRect), WEX::Common::String().Format(
                L"Uniform presenter must preserve app-configured NormalizedSourceRect even when cached UniformToFill presenter still holds player: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                callerZoomRect.X, callerZoomRect.Y, callerZoomRect.Width, callerZoomRect.Height,
                actualAppRect.X, actualAppRect.Y, actualAppRect.Width, actualAppRect.Height));

            LOG_OUTPUT(L"Attach a Uniform presenter while UniformToFill presenter remains live in the tree: Uniform resets crop without per-frame fighting.");
            RunOnUIThread([&]()
            {
                scene.root->Children->Clear();
                scene.root->Children->Append(scene.presenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(croppedRect, L"Live UniformToFill presenter reapplies crop");

            RunOnUIThread([&]()
            {
                liveUniformPresenter->MediaPlayer = scene.player;
                scene.root->Children->Append(liveUniformPresenter);
            });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(fullRect, L"Newly attached Uniform presenter resets live UniformToFill presenter's crop");
            TestServices::WindowHelper->SynchronouslyTickUIThread(5);

            wf::Rect rectAfterLiveTicks{};
            RunOnUIThread([&]() { rectAfterLiveTicks = scene.player->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(rectAfterLiveTicks, fullRect), WEX::Common::String().Format(
                L"Live UniformToFill presenter does not fight newly attached Uniform presenter: expected (%.3f,%.3f,%.3f,%.3f), actual (%.3f,%.3f,%.3f,%.3f)",
                fullRect.X, fullRect.Y, fullRect.Width, fullRect.Height,
                rectAfterLiveTicks.X, rectAfterLiveTicks.Y, rectAfterLiveTicks.Width, rectAfterLiveTicks.Height));

            LOG_OUTPUT(L"Detach Uniform presenter: remaining live UniformToFill presenter reclaims and reapplies its crop.");
            RunOnUIThread([&]() { liveUniformPresenter->MediaPlayer = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            waitForMainRect(croppedRect, L"Detaching Uniform presenter lets remaining live UniformToFill presenter reapply crop");
        }

        //------------------------------------------------------------------------
        // Test case: UniformToFill source change starting a preroll MediaBreak
        // revalidates the active playback session and crops the break session
        //------------------------------------------------------------------------
        void MediaPresenterLayoutAndPowerTests::UniformToFillSourceChangeCropsPrerollBreakSession()
        {
            TestCleanupWrapper cleanup;
            PresenterScene scene;

            const wf::Rect fullRect(0.0f, 0.0f, 1.0f, 1.0f);
            const wf::Rect croppedRect(0.25f, 0.0f, 0.5f, 1.0f);

            auto breakStarted = std::make_shared<Event>();
            auto breakStartedRegistration = CreateSafeEventRegistration(wmpb::MediaBreakManager, BreakStarted);

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;

                breakStartedRegistration.Attach(
                    scene.player->BreakManager,
                    ref new wf::TypedEventHandler<wmpb::MediaBreakManager^, wmpb::MediaBreakStartedEventArgs^>(
                        [breakStarted](wmpb::MediaBreakManager^, wmpb::MediaBreakStartedEventArgs^)
                        {
                            breakStarted->Set();
                        }));

                scene.presenter = ref new xaml_controls::MediaPlayerPresenter();
                scene.presenter->Width = static_cast<double>(c_videoHeight);
                scene.presenter->Height = static_cast<double>(c_videoHeight);
                scene.presenter->Stretch = xaml_media::Stretch::UniformToFill;
                scene.presenter->MediaPlayer = scene.player;

                scene.root->Children->Append(scene.presenter);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Open initial 128x64 source under Stretch=UniformToFill to cache the (0.25,0,0.5,1) crop.");
            OpenAndWait(scene.player, [&]() { scene.player->Source = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond); });
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->PlaybackSession->PlaybackState == wmpb::MediaPlaybackState::Paused &&
                    scene.player->PlaybackSession->NaturalVideoWidth == c_videoWidth &&
                    scene.player->PlaybackSession->NaturalVideoHeight == c_videoHeight;
            }, c_mediaTimeout), L"Precondition: initial 128x64 video is paused");
            WaitForSessionSourceRect([&]() { return scene.player->PlaybackSession; }, croppedRect, L"Initial source is cropped on main session", true /*tickEachPoll*/);

            wf::Rect initialBreakRect{};
            RunOnUIThread([&]() { initialBreakRect = scene.player->BreakManager->PlaybackSession->NormalizedSourceRect; });
            VERIFY_IS_TRUE(RectMatches(initialBreakRect, fullRect), L"Precondition: break playback session starts full-frame");

            LOG_OUTPUT(L"Switch to a new 128x64 source with a 128x64 preroll break and start playback.");
            RunOnUIThread([&]()
            {
                auto content = CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond);
                auto preroll = ref new wmpb::MediaBreak(wmpb::MediaBreakInsertionMethod::Interrupt);
                preroll->PlaybackList->Items->Append(CreateNv12Item(c_videoWidth, c_videoHeight, 10 * c_hnsPerSecond));
                content->BreakSchedule->PrerollBreak = preroll;
                scene.player->Source = content;
                scene.player->Play();
            });

            VERIFY_IS_TRUE(breakStarted->WaitForNoThrow(c_mediaTimeout), L"Precondition: preroll MediaBreak started");
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                return scene.player->BreakManager->CurrentBreak != nullptr;
            }, c_mediaTimeout), L"Precondition: BreakManager reports an active CurrentBreak");

            WaitForSessionSourceRect(
                [&]() { return scene.player->BreakManager->PlaybackSession; },
                croppedRect,
                L"UniformToFill crops the preroll break playback session even when sourceRect matches the previous source's crop",
                true /*tickEachPoll*/);

            LOG_OUTPUT(L"Switch to Stretch=Uniform while break is active: both break and main owned crops restore to full frame.");
            RunOnUIThread([&]() { scene.presenter->Stretch = xaml_media::Stretch::Uniform; });
            TestServices::WindowHelper->WaitForIdle();
            WaitForSessionSourceRect(
                [&]() { return scene.player->BreakManager->PlaybackSession; },
                fullRect,
                L"Switching to Uniform restores break session crop",
                true /*tickEachPoll*/);
            WaitForSessionSourceRect(
                [&]() { return scene.player->PlaybackSession; },
                fullRect,
                L"Switching to Uniform restores main session crop",
                true /*tickEachPoll*/);

            RunOnUIThread([&]() { scene.player->Pause(); });
        }
    } } }
} } } }
