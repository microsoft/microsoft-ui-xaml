// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XcpDispatcherIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <RuntimeEnabledFeaturesEnum.h>
#include <Microsoft.UI.Interop.h>
#include <atomic>
#include <cmath>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#pragma warning(disable:4698) // DispatcherQueueController::ShutdownQueue is marked experimental.

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    namespace
    {
        using Feature = RuntimeFeatureBehavior::RuntimeEnabledFeature;

        // Sets process-wide runtime feature overrides and restores the first-seen values, never throwing.
        class FeatureOverrides
        {
        public:
            FeatureOverrides() = default;
            FeatureOverrides(const FeatureOverrides&) = delete;
            FeatureOverrides& operator=(const FeatureOverrides&) = delete;

            ~FeatureOverrides()
            {
                for (auto it = m_saved.rbegin(); it != m_saved.rend(); ++it)
                {
                    try
                    {
                        bool ignored = false;
                        TestServices::Utilities->SetRuntimeEnabledFeatureOverride(static_cast<int>(it->first), it->second, &ignored);
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Cleanup: restoring runtime feature %d failed.", static_cast<int>(it->first));
                    }
                }
            }

            void Set(Feature feature, bool enabled)
            {
                bool previous = false;
                TestServices::Utilities->SetRuntimeEnabledFeatureOverride(static_cast<int>(feature), enabled, &previous);
                for (const auto& entry : m_saved)
                {
                    if (entry.first == feature)
                    {
                        return;
                    }
                }
                m_saved.emplace_back(feature, previous);
            }

        private:
            std::vector<std::pair<Feature, bool>> m_saved;
        };

        struct SizeRecord
        {
            wf::Size previous;
            wf::Size current;
        };

        // Touched only on the UI thread; read back inside RunOnUIThread.
        struct LayoutLog
        {
            int loadedCount = 0;
            std::vector<SizeRecord> sizes;
        };

        xaml_controls::Border^ LoadTrackedBorder(double width, double height, const std::shared_ptr<LayoutLog>& log)
        {
            xaml_controls::Border^ border = nullptr;
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                border = ref new xaml_controls::Border();
                border->Width = width;
                border->Height = height;
                border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                border->VerticalAlignment = xaml::VerticalAlignment::Top;
                border->Loaded += ref new xaml::RoutedEventHandler([log](Platform::Object^, xaml::RoutedEventArgs^) { ++log->loadedCount; });
                border->SizeChanged += ref new xaml::SizeChangedEventHandler([log](Platform::Object^, xaml::SizeChangedEventArgs^ e)
                {
                    log->sizes.push_back({ e->PreviousSize, e->NewSize });
                });
                root->Children->Append(border);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return border;
        }

        void VerifySizeRecord(const std::vector<SizeRecord>& sizes, size_t index, float prevW, float prevH, float newW, float newH)
        {
            VERIFY_IS_TRUE(index < sizes.size());
            const auto& r = sizes[index];
            LOG_OUTPUT(L"SizeChanged[%u]: (%.1f,%.1f) -> (%.1f,%.1f)", static_cast<unsigned>(index), r.previous.Width, r.previous.Height, r.current.Width, r.current.Height);
            VERIFY_ARE_EQUAL(prevW, r.previous.Width);
            VERIFY_ARE_EQUAL(prevH, r.previous.Height);
            VERIFY_ARE_EQUAL(newW, r.current.Width);
            VERIFY_ARE_EQUAL(newH, r.current.Height);
        }

        // Signals when the observed element is laid out at the armed target width (set on the UI thread).
        struct WidthSignal
        {
            std::atomic<float> target { -1.0f };
            Event reached;
        };

        void ArmWidthSignal(const std::shared_ptr<WidthSignal>& signal, float width)
        {
            signal->reached.Reset();
            signal->target.store(width);
        }

        // Bounded wait for the armed layout; a timeout is reported through the caller's VERIFY instead of a hang.
        // The resume-dispatch test hook is deliberately NOT called on a timeout: the test cannot tell a dispatcher left
        // suspended from a running one that stalled, and the hook fails fast unless the dispatcher is suspended. The caller
        // skips its idle-waiting cleanup after a timeout and runs in its own host (IsolationLevel=Method).
        bool WaitForWidth(const std::shared_ptr<WidthSignal>& signal)
        {
            const bool laidOut = signal->reached.WaitForNoThrow(std::chrono::milliseconds(10000));
            if (!laidOut)
            {
                LOG_OUTPUT(L"No layout at width %.0f within 10 s.", signal->target.load());
            }
            return laidOut;
        }

        struct IslandThreadResult
        {
            std::atomic<HRESULT> hr { S_OK };
            std::atomic<bool> windowCreated { false };
            std::atomic<bool> loadedBeforeShutdown { false };
            std::atomic<int> loadedCount { 0 };
            std::atomic<int> unloadedCount { 0 };
            std::atomic<int> unloadedAtShutdownReturn { -1 };
            Event done;
        };

        LRESULT CALLBACK DispatcherTestWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            return ::DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        const wchar_t c_hostWindowClassName[] = L"XcpDispatcherIntegrationTests_Host";

        const wchar_t* EnsureWindowClass()
        {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = DispatcherTestWndProc;
            wc.hInstance = ::GetModuleHandleW(nullptr);
            wc.lpszClassName = c_hostWindowClassName;
            ::RegisterClassExW(&wc); // Fails harmlessly with ERROR_CLASS_ALREADY_EXISTS on later calls.
            return c_hostWindowClassName;
        }

        // The class's WndProc lives in this test DLL, so the class must not outlive the test that registered it.
        void UnregisterWindowClassNoThrow()
        {
            if (!::UnregisterClassW(c_hostWindowClassName, ::GetModuleHandleW(nullptr)))
            {
                const DWORD error = ::GetLastError();
                if (error != ERROR_CLASS_DOES_NOT_EXIST)
                {
                    LOG_OUTPUT(L"Cleanup: UnregisterClassW failed with %u.", error);
                }
            }
        }

        bool PumpUntil(const std::function<bool()>& condition, ULONGLONG timeoutMs)
        {
            const ULONGLONG start = ::GetTickCount64();
            for (;;)
            {
                MSG msg = {};
                while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
                {
                    ::TranslateMessage(&msg);
                    ::DispatchMessageW(&msg);
                }
                if (condition())
                {
                    return true;
                }
                if (::GetTickCount64() - start > timeoutMs)
                {
                    return false;
                }
                ::MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
            }
        }

        // A dedicated XAML UI thread: island with a Button, then a layout change and the DispatcherQueue shutdown in
        // the same turn, so the core drains a pending tick while the reentrancy checks are on and is then destroyed.
        void RunIslandLifetimeThread(std::shared_ptr<IslandThreadResult> result)
        {
            auto signalDone = wil::scope_exit([result]() { result->done.Set(); });
            if (FAILED(::RoInitialize(RO_INIT_SINGLETHREADED)))
            {
                result->hr = E_FAIL;
                return;
            }
            auto uninit = wil::scope_exit([]() { ::RoUninitialize(); });

            HWND hwnd = nullptr;
            auto destroyWindow = wil::scope_exit([&hwnd]() { if (hwnd) { ::DestroyWindow(hwnd); } });
            try
            {
                auto dqc = msy::DispatcherQueueController::CreateOnCurrentThread();
                auto wxm = xaml_hosting::WindowsXamlManager::InitializeForCurrentThread();

                hwnd = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, EnsureWindowClass(), L"", WS_POPUP,
                    20, 20, 240, 160, nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
                result->windowCreated = hwnd != nullptr;
                if (!hwnd)
                {
                    result->hr = HRESULT_FROM_WIN32(::GetLastError());
                    dqc->ShutdownQueue();
                    return;
                }
                ::ShowWindow(hwnd, SW_SHOWNOACTIVATE);

                ABI::Microsoft::UI::WindowId abiId = {};
                THROW_IF_FAILED(ABI::Microsoft::UI::GetWindowIdFromWindow(hwnd, &abiId));
                auto source = ref new xaml_hosting::DesktopWindowXamlSource();
                source->Initialize(mu::WindowId{ abiId.Value });

                auto button = ref new xaml_controls::Button();
                button->Width = 101;
                button->Height = 37;
                button->Loaded += ref new xaml::RoutedEventHandler([result](Platform::Object^, xaml::RoutedEventArgs^) { ++result->loadedCount; });
                button->Unloaded += ref new xaml::RoutedEventHandler([result](Platform::Object^, xaml::RoutedEventArgs^) { ++result->unloadedCount; });
                auto panel = ref new xaml_controls::StackPanel();
                panel->Children->Append(button);
                source->Content = panel;

                result->loadedBeforeShutdown = PumpUntil([result]() { return result->loadedCount.load() > 0; }, 10000);

                // No message is pumped between these calls: the tick requested by the resize is still queued when the
                // shutdown drains the dispatcher.
                button->Width = 157;
                delete source;
                source = nullptr;
                delete wxm;
                dqc->ShutdownQueue();
                result->unloadedAtShutdownReturn = result->unloadedCount.load();

                wxm = nullptr;
                button = nullptr;
                panel = nullptr;
                PumpUntil([]() { return false; }, 300);
            }
            catch (Platform::Exception^ e)
            {
                result->hr = e->HResult;
            }
            catch (...)
            {
                result->hr = E_UNEXPECTED;
            }
        }
    }

    bool XcpDispatcherIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XcpDispatcherIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XcpDispatcherIntegrationTests::TestCleanup()
    {
        UnregisterWindowClassNoThrow();
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XcpDispatcherIntegrationTests::VerifyLayoutAndPaintStayLiveWithDispatcherReentrancyChecks()
    {
        TestCleanupWrapper cleanup;
        FeatureOverrides features;
        features.Set(Feature::EnableReentrancyChecks, true);

        // Exact DIP sizes below: pin the scale (the per-test cleanup resets the override).
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto log = std::make_shared<LayoutLog>();
        auto border = LoadTrackedBorder(137, 61, log);

        LOG_OUTPUT(L"Phase A: reentrancy checks on, injected WM_PAINT, then a resize.");
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]() { xamlRoot = border->XamlRoot; });
        VERIFY_IS_NOT_NULL(xamlRoot);
        TestServices::WindowHelper->InjectWindowMessage(WM_PAINT, 0, 0, xamlRoot);
        RunOnUIThread([&]() { border->Width = 211; });
        TestServices::WindowHelper->WaitForIdle();

        double widthA = 0, heightA = 0;
        RunOnUIThread([&]() { widthA = border->ActualWidth; heightA = border->ActualHeight; });
        VERIFY_ARE_EQUAL(211.0, widthA);
        VERIFY_ARE_EQUAL(61.0, heightA);

        LOG_OUTPUT(L"Phase B: only the allow-paused variant of the checks is on.");
        features.Set(Feature::EnableReentrancyChecks, false);
        features.Set(Feature::EnableReentrancyChecksAllowPaused, true);
        RunOnUIThread([&]() { border->Height = 97; });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Phase C: the test pauses dispatch at the end of the tick that lays out Width=300.");
        auto armed = std::make_shared<std::atomic<bool>>(false);
        auto pausedByTest = std::make_shared<std::atomic<bool>>(false);
        auto pausedEvent = std::make_shared<Event>();
        TestServices::WindowHelper->SetPostTickCallback(ref new PostTickCallback([armed, pausedByTest, pausedEvent]()
        {
            if (armed->exchange(false))
            {
                TestServices::WindowHelper->PauseNewDispatchForTest();
                pausedByTest->store(true);
                pausedEvent->Set();
            }
        }));
        auto resumeGuard = wil::scope_exit([armed, pausedByTest]()
        {
            try
            {
                armed->store(false);
                TestServices::WindowHelper->SetPostTickCallback(nullptr);
                if (pausedByTest->exchange(false))
                {
                    TestServices::WindowHelper->ResumeNewDispatchForTest();
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: resuming dispatch failed.");
            }
        });

        RunOnUIThread([&]()
        {
            armed->store(true);
            border->Width = 300;
        });
        pausedEvent->WaitForDefault();
        TestServices::WindowHelper->SetPostTickCallback(nullptr);

        double widthPaused = 0, heightPaused = 0;
        size_t sizesPaused = 0;
        RunOnUIThread([&]()
        {
            widthPaused = border->ActualWidth;
            border->Height = 150;
        });
        ::Sleep(300);
        RunOnUIThread([&]()
        {
            heightPaused = border->ActualHeight;
            sizesPaused = log->sizes.size();
        });

        pausedByTest->store(false);
        TestServices::WindowHelper->ResumeNewDispatchForTest();
        TestServices::WindowHelper->WaitForIdle();

        double widthFinal = 0, heightFinal = 0;
        int loadedFinal = 0;
        std::vector<SizeRecord> sizes;
        RunOnUIThread([&]()
        {
            widthFinal = border->ActualWidth;
            heightFinal = border->ActualHeight;
            loadedFinal = log->loadedCount;
            sizes = log->sizes;
        });

        LOG_OUTPUT(L"Paused: ActualWidth=%.1f ActualHeight=%.1f SizeChanged=%u", widthPaused, heightPaused, static_cast<unsigned>(sizesPaused));
        VERIFY_ARE_EQUAL(300.0, widthPaused);
        VERIFY_ARE_EQUAL(97.0, heightPaused);
        VERIFY_ARE_EQUAL(300.0, widthFinal);
        VERIFY_ARE_EQUAL(150.0, heightFinal);
        VERIFY_ARE_EQUAL(1, loadedFinal);
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned>(sizesPaused));
        VERIFY_ARE_EQUAL(5u, static_cast<unsigned>(sizes.size()));
        VerifySizeRecord(sizes, 0, 0, 0, 137, 61);
        VerifySizeRecord(sizes, 1, 137, 61, 211, 61);
        VerifySizeRecord(sizes, 2, 211, 61, 211, 97);
        VerifySizeRecord(sizes, 3, 211, 97, 300, 97);
        VerifySizeRecord(sizes, 4, 300, 97, 300, 150);
    }

    void XcpDispatcherIntegrationTests::VerifyDispatchPauseRequestedInRenderedHandlerEndsWithHandler()
    {
        // The default cleanup (WaitForIdle + ResetWindowContentAndWaitForIdle) unless a layout wait timed out: then the
        // dispatcher may have been left suspended, so an idle wait could never finish. That host is discarded after this
        // method (IsolationLevel=Method) instead.
        auto layoutTimedOut = std::make_shared<bool>(false);
        TestCleanupWrapper cleanup([layoutTimedOut]()
        {
            if (!*layoutTimedOut)
            {
                TestServices::WindowHelper->WaitForIdle();
                TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            }
        });
        // Exact DIP widths below: pin the scale (the per-test cleanup resets the override).
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto log = std::make_shared<LayoutLog>();
        auto border = LoadTrackedBorder(120, 48, log);

        // 0 = disarmed, 1 = pause without resume, 2 = balanced pause/resume.
        auto mode = std::make_shared<std::atomic<int>>(0);
        auto armedRuns = std::make_shared<std::atomic<int>>(0);
        auto ran = std::make_shared<Event>();
        wf::EventRegistrationToken renderedToken = {};
        RunOnUIThread([&]()
        {
            auto element = safe_cast<xaml::IUIElementPrivate^>(border);
            renderedToken = xaml_media::CompositionTarget::Rendered += ref new wf::EventHandler<xaml_media::RenderedEventArgs^>(
                [mode, armedRuns, ran, element](Platform::Object^, xaml_media::RenderedEventArgs^)
            {
                const int current = mode->exchange(0);
                if (current == 1 || current == 2)
                {
                    element->PauseNewDispatchIfAvailable();
                    if (current == 2)
                    {
                        element->ResumeNewDispatchIfAvailable();
                    }
                    ++(*armedRuns);
                    ran->Set();
                }
            });
        });
        auto removeRendered = wil::scope_exit([&renderedToken]()
        {
            try
            {
                RunOnUIThread([&]() { xaml_media::CompositionTarget::Rendered -= renderedToken; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the Rendered handler failed.");
            }
        });

        auto readWidth = [&]()
        {
            double width = 0;
            RunOnUIThread([&]() { width = border->ActualWidth; });
            return width;
        };

        auto widthSignal = std::make_shared<WidthSignal>();
        wf::EventRegistrationToken sizeToken = {};
        RunOnUIThread([&]()
        {
            sizeToken = border->SizeChanged += ref new xaml::SizeChangedEventHandler([widthSignal](Platform::Object^, xaml::SizeChangedEventArgs^ e)
            {
                if (std::fabs(e->NewSize.Width - widthSignal->target.load()) < 0.5f)
                {
                    widthSignal->reached.Set();
                }
            });
        });
        auto removeSizeChanged = wil::scope_exit([&border, &sizeToken]()
        {
            try
            {
                RunOnUIThread([&]() { border->SizeChanged -= sizeToken; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the SizeChanged handler failed.");
            }
        });

        auto waitForWidth = [&]()
        {
            const bool laidOut = WaitForWidth(widthSignal);
            *layoutTimedOut = *layoutTimedOut || !laidOut;
            return laidOut;
        };

        LOG_OUTPUT(L"(a) Pause inside Rendered without a resume; later layout must still run after the handler returns.");
        RunOnUIThread([&]() { mode->store(1); border->Width = 200; });
        ran->WaitForDefault();
        ran->Reset();
        ArmWidthSignal(widthSignal, 260);
        RunOnUIThread([&]() { border->Width = 260; });
        VERIFY_IS_TRUE(waitForWidth(), L"Width=260 is laid out after the Rendered handler that paused dispatch returned.");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(260.0, readWidth());

        LOG_OUTPUT(L"(b) Balanced pause/resume inside Rendered.");
        ArmWidthSignal(widthSignal, 300);
        RunOnUIThread([&]() { mode->store(2); border->Width = 300; });
        ran->WaitForDefault();
        VERIFY_IS_TRUE(waitForWidth(), L"Width=300 is laid out.");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(300.0, readWidth());

        LOG_OUTPUT(L"(c) A pause request outside Rendered does not stop later layout.");
        ArmWidthSignal(widthSignal, 333);
        RunOnUIThread([&]()
        {
            safe_cast<xaml::IUIElementPrivate^>(border)->PauseNewDispatchIfAvailable();
            border->Width = 333;
        });
        VERIFY_IS_TRUE(waitForWidth(), L"Width=333 is laid out after a pause request outside Rendered.");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(333.0, readWidth());

        std::vector<SizeRecord> sizes;
        double height = 0;
        RunOnUIThread([&]() { sizes = log->sizes; height = border->ActualHeight; });
        VERIFY_ARE_EQUAL(2, armedRuns->load());
        VERIFY_ARE_EQUAL(48.0, height);
        const float expectedWidths[] = { 120, 200, 260, 300, 333 };
        VERIFY_ARE_EQUAL(static_cast<unsigned>(ARRAYSIZE(expectedWidths)), static_cast<unsigned>(sizes.size()));
        for (size_t i = 0; i < ARRAYSIZE(expectedWidths) && i < sizes.size(); ++i)
        {
            VERIFY_ARE_EQUAL(expectedWidths[i], sizes[i].current.Width);
            VERIFY_ARE_EQUAL(48.0f, sizes[i].current.Height);
        }
    }

    void XcpDispatcherIntegrationTests::CoreShutdownWithPendingReentrancyCheckIsSafe()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid(); });
        TestServices::WindowHelper->WaitForIdle();

        FeatureOverrides features;
        features.Set(Feature::EnableReentrancyChecks, true);

        // The second island thread proves the process can still start a XAML core after the first one shut down.
        for (int run = 1; run <= 2; ++run)
        {
            LOG_OUTPUT(L"Island thread run %d.", run);
            auto result = std::make_shared<IslandThreadResult>();
            std::thread uiThread([result]() { RunIslandLifetimeThread(result); });
            const bool finished = result->done.WaitForNoThrow(std::chrono::milliseconds(60000));
            if (finished)
            {
                uiThread.join();
            }
            else
            {
                uiThread.detach();
            }

            LOG_OUTPUT(L"hr=0x%08x loaded=%d unloaded=%d unloadedAtShutdownReturn=%d", static_cast<unsigned>(result->hr.load()),
                result->loadedCount.load(), result->unloadedCount.load(), result->unloadedAtShutdownReturn.load());
            VERIFY_IS_TRUE(finished);
            VERIFY_IS_TRUE(result->windowCreated.load());
            VERIFY_ARE_EQUAL(S_OK, result->hr.load());
            VERIFY_IS_TRUE(result->loadedBeforeShutdown.load());
            VERIFY_ARE_EQUAL(1, result->loadedCount.load());
            // The shutdown drains outstanding async work, so Unloaded has fired exactly once when it returns.
            VERIFY_ARE_EQUAL(1, result->unloadedAtShutdownReturn.load());
            VERIFY_ARE_EQUAL(1, result->unloadedCount.load());
        }
    }

} } } } } }
