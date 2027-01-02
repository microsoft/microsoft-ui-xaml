// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>

#include <memory>
#include <roapi.h>
#include <string>
#include <thread>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#ifdef MUX_PRERELEASE
namespace
{
    HWND GetClosingTestHwnd(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&windowNative)));
        VERIFY_IS_NOT_NULL(windowNative.Get());

        HWND hwnd = nullptr;
        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&hwnd));
        VERIFY_IS_TRUE(hwnd != nullptr);
        return hwnd;
    }

    // Win32 synthesizes WM_QUIT from PostQuitMessage() only after posted messages ahead of it
    // are drained, so pump pending messages until WM_QUIT is observed or the queue is empty.
    bool DrainMessagesCheckingForQuit()
    {
        MSG msg{};
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                return true;
            }
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        return false;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    void WindowIntegrationTests::WindowClosingProgrammaticCloseRaisesClosingBeforeClosed()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            struct State
            {
                std::vector<std::wstring> events;
                bool defaultCancelWasFalse = false;
                bool senderMatchedWindow = false;
            };
            auto state = std::make_shared<State>();
            xaml::Window^ expectedWindow = window.get();

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state, expectedWindow](Platform::Object^ sender, xaml::WindowClosingEventArgs^ args)
                {
                    state->events.push_back(L"Closing");
                    state->defaultCancelWasFalse = !args->Cancel;
                    state->senderMatchedWindow = (sender == expectedWindow);
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    state->events.push_back(L"Closed");
                });

            auto revokeHandlers = wil::scope_exit([expectedWindow, closingToken, closedToken]()
            {
                expectedWindow->Closing -= closingToken;
                expectedWindow->Closed -= closedToken;
            });

            window->Close();

            VERIFY_ARE_EQUAL(static_cast<size_t>(2), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing"), state->events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closed"), state->events[1]);
            VERIFY_IS_TRUE(state->defaultCancelWasFalse);
            VERIFY_IS_TRUE(state->senderMatchedWindow);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingCancelPreventsCloseAndAllowsSubsequentClose()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            struct State
            {
                bool shouldCancel = true;
                std::vector<std::wstring> events;
            };
            auto state = std::make_shared<State>();
            xaml::Window^ rawWindow = window.get();

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    VERIFY_IS_FALSE(args->Cancel);
                    state->events.push_back(state->shouldCancel ? L"Closing:Cancel" : L"Closing:Allow");
                    args->Cancel = state->shouldCancel;
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    state->events.push_back(L"Closed");
                });

            auto revokeHandlers = wil::scope_exit([rawWindow, closingToken, closedToken, state]()
            {
                state->shouldCancel = false;
                rawWindow->Closing -= closingToken;
                rawWindow->Closed -= closedToken;
            });

            // First Close() is canceled by Closing handler.
            window->Close();

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), state->events[0]);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // Window remains functional after canceled close.
            window->Title = L"Still Alive";
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(window->Title, L"Still Alive"));

            // Subsequent Close() with Cancel == false fires Closing -> Closed and closes the window.
            state->shouldCancel = false;
            window->Close();

            VERIFY_ARE_EQUAL(static_cast<size_t>(3), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), state->events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Allow"), state->events[1]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closed"), state->events[2]);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingWmCloseTriggersCancelableAndNonCanceledClose()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            struct State
            {
                bool shouldCancel = true;
                std::vector<std::wstring> events;
            };
            auto state = std::make_shared<State>();
            xaml::Window^ rawWindow = window.get();

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    state->events.push_back(state->shouldCancel ? L"Closing:Cancel" : L"Closing:Allow");
                    args->Cancel = state->shouldCancel;
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    state->events.push_back(L"Closed");
                });

            auto revokeHandlers = wil::scope_exit([rawWindow, closingToken, closedToken, state]()
            {
                state->shouldCancel = false;
                rawWindow->Closing -= closingToken;
                rawWindow->Closed -= closedToken;
            });

            // WM_CLOSE canceled by Window.Closing keeps the window open and suppresses Closed.
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), state->events[0]);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // WM_CLOSE allowed by Window.Closing fires Closing -> Closed and destroys the window.
            state->shouldCancel = false;
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(3), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), state->events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Allow"), state->events[1]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closed"), state->events[2]);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingAppWindowClosingInteractionOnWmClose()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            struct State
            {
                bool cancelInAppWindow = true;
                std::vector<std::wstring> events;
            };
            auto state = std::make_shared<State>();
            xaml::Window^ rawWindow = window.get();
            ::Microsoft::UI::Windowing::AppWindow^ appWindow = window->AppWindow;

            auto appWindowClosingToken = appWindow->Closing += ref new wf::TypedEventHandler<
                ::Microsoft::UI::Windowing::AppWindow^,
                ::Microsoft::UI::Windowing::AppWindowClosingEventArgs^>(
                [state](::Microsoft::UI::Windowing::AppWindow^, ::Microsoft::UI::Windowing::AppWindowClosingEventArgs^ args)
                {
                    state->events.push_back(state->cancelInAppWindow ? L"AppWindow.Closing:Cancel" : L"AppWindow.Closing:Allow");
                    args->Cancel = state->cancelInAppWindow;
                });

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^)
                {
                    state->events.push_back(L"Window.Closing");
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    state->events.push_back(L"Window.Closed");
                });

            auto revokeHandlers = wil::scope_exit([rawWindow, appWindow, appWindowClosingToken, closingToken, closedToken, state]()
            {
                state->cancelInAppWindow = false;
                appWindow->Closing -= appWindowClosingToken;
                rawWindow->Closing -= closingToken;
                rawWindow->Closed -= closedToken;
            });

            // When AppWindow.Closing cancels WM_CLOSE, neither Window.Closing nor Window.Closed fires.
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"AppWindow.Closing:Cancel"), state->events[0]);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // When AppWindow.Closing allows WM_CLOSE, order is AppWindow.Closing -> Window.Closing -> Window.Closed.
            state->events.clear();
            state->cancelInAppWindow = false;
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(3), state->events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"AppWindow.Closing:Allow"), state->events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Window.Closing"), state->events[1]);
            VERIFY_ARE_EQUAL(std::wstring(L"Window.Closed"), state->events[2]);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingMultipleSubscribersShareArgsAndUnsubscribe()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            struct State
            {
                int firstHandlerCalls = 0;
                int secondHandlerCalls = 0;
                bool secondSawCancelTrue = false;
                int closedCalls = 0;
            };
            auto state = std::make_shared<State>();
            xaml::Window^ rawWindow = window.get();

            auto token1 = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++state->firstHandlerCalls;
                    args->Cancel = true;
                });

            auto token2 = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++state->secondHandlerCalls;
                    if (state->firstHandlerCalls == 1)
                    {
                        state->secondSawCancelTrue = args->Cancel;
                    }
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++state->closedCalls;
                });

            auto revokeHandlers = wil::scope_exit([rawWindow, token1, token2, closedToken]()
            {
                rawWindow->Closing -= token1;
                rawWindow->Closing -= token2;
                rawWindow->Closed -= closedToken;
            });

            // Both handlers receive the same WindowClosingEventArgs; handler 1 sets Cancel = true, handler 2 observes it.
            window->Close();

            VERIFY_ARE_EQUAL(1, state->firstHandlerCalls);
            VERIFY_ARE_EQUAL(1, state->secondHandlerCalls);
            VERIFY_IS_TRUE(state->secondSawCancelTrue);
            VERIFY_ARE_EQUAL(0, state->closedCalls);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // Unsubscribe handler 1; next Close() invokes only handler 2 (which leaves Cancel == false) and closes.
            window->Closing -= token1;
            window->Close();

            VERIFY_ARE_EQUAL(1, state->firstHandlerCalls);
            VERIFY_ARE_EQUAL(2, state->secondHandlerCalls);
            VERIFY_ARE_EQUAL(1, state->closedCalls);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));

            // Removing the remaining token after close is safe.
            window->Closing -= token2;
            window->Closed -= closedToken;
            revokeHandlers.release();
        });
    }

    void WindowIntegrationTests::WindowClosingReentrantCloseIsSafeNoOp()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            struct State
            {
                bool shouldCancel = true;
                int closingCalls = 0;
                int closedCalls = 0;
                bool closedFiredDuringClosing = false;
            };
            auto state = std::make_shared<State>();
            xaml::Window^ rawWindow = window.get();

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state, rawWindow](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++state->closingCalls;
                    const int closedBefore = state->closedCalls;
                    // Re-entrant Close() must be a no-op while m_bIsClosing is true.
                    rawWindow->Close();
                    if (state->closedCalls != closedBefore)
                    {
                        state->closedFiredDuringClosing = true;
                    }
                    args->Cancel = state->shouldCancel;
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++state->closedCalls;
                });

            auto revokeHandlers = wil::scope_exit([rawWindow, closingToken, closedToken, state]()
            {
                state->shouldCancel = false;
                rawWindow->Closing -= closingToken;
                rawWindow->Closed -= closedToken;
            });

            // Re-entrant Close() while canceling: no recursion, no Closed, window stays open.
            window->Close();

            VERIFY_ARE_EQUAL(1, state->closingCalls);
            VERIFY_ARE_EQUAL(0, state->closedCalls);
            VERIFY_IS_FALSE(state->closedFiredDuringClosing);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // Re-entrant Close() while allowing close: no recursion, Closed fires once after Closing returns.
            state->shouldCancel = false;
            window->Close();

            VERIFY_ARE_EQUAL(2, state->closingCalls);
            VERIFY_ARE_EQUAL(1, state->closedCalls);
            VERIFY_IS_FALSE(state->closedFiredDuringClosing);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingClosedHandledBackwardsCompatibility()
    {
        TestCleanupWrapper cleanup;

        // Case 1: No Window.Closing subscribers; Window.Closed Handled = true cancels close.
        {
            WindowAutoCloser window;
            RunOnUIThread([&]()
            {
                window.Attach(ref new xaml::Window());
                window->Activate();

                const HWND hwnd = GetClosingTestHwnd(window.get());
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                struct State
                {
                    bool handleClosed = true;
                    int closedCalls = 0;
                };
                auto state = std::make_shared<State>();
                xaml::Window^ rawWindow = window.get();

                auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                    [state](Platform::Object^, xaml::WindowEventArgs^ args)
                    {
                        ++state->closedCalls;
                        args->Handled = state->handleClosed;
                    });

                auto revokeHandlers = wil::scope_exit([rawWindow, closedToken, state]()
                {
                    state->handleClosed = false;
                    rawWindow->Closed -= closedToken;
                });

                window->Close();
                VERIFY_ARE_EQUAL(1, state->closedCalls);
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                state->handleClosed = false;
                window->Close();
                VERIFY_ARE_EQUAL(2, state->closedCalls);
                VERIFY_IS_FALSE(!!::IsWindow(hwnd));
            });
        }

        // Case 2: Window.Closing subscriber leaves Cancel = false; Window.Closed Handled = true still cancels close.
        {
            WindowAutoCloser window;
            RunOnUIThread([&]()
            {
                window.Attach(ref new xaml::Window());
                window->Activate();

                const HWND hwnd = GetClosingTestHwnd(window.get());
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                struct State
                {
                    bool handleClosed = true;
                    std::vector<std::wstring> events;
                };
                auto state = std::make_shared<State>();
                xaml::Window^ rawWindow = window.get();

                auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                    [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                    {
                        VERIFY_IS_FALSE(args->Cancel);
                        state->events.push_back(L"Closing");
                    });

                auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                    [state](Platform::Object^, xaml::WindowEventArgs^ args)
                    {
                        state->events.push_back(state->handleClosed ? L"Closed:Handled" : L"Closed:Allow");
                        args->Handled = state->handleClosed;
                    });

                auto revokeHandlers = wil::scope_exit([rawWindow, closingToken, closedToken, state]()
                {
                    state->handleClosed = false;
                    rawWindow->Closing -= closingToken;
                    rawWindow->Closed -= closedToken;
                });

                window->Close();
                VERIFY_ARE_EQUAL(static_cast<size_t>(2), state->events.size());
                VERIFY_ARE_EQUAL(std::wstring(L"Closing"), state->events[0]);
                VERIFY_ARE_EQUAL(std::wstring(L"Closed:Handled"), state->events[1]);
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                state->handleClosed = false;
                window->Close();
                VERIFY_ARE_EQUAL(static_cast<size_t>(4), state->events.size());
                VERIFY_ARE_EQUAL(std::wstring(L"Closing"), state->events[2]);
                VERIFY_ARE_EQUAL(std::wstring(L"Closed:Allow"), state->events[3]);
                VERIFY_IS_FALSE(!!::IsWindow(hwnd));
            });
        }
    }

    void WindowIntegrationTests::WindowClosingApplicationExitCanceledInOnLastWindowCloseMode()
    {
        TestCleanupWrapper cleanup;

        // Run on a dedicated STA thread with its own DXamlCore so Application::Current->Exit()
        // and WM_QUIT stay completely isolated from the TAEF test host UI thread.
        struct Result
        {
            HRESULT roInitHr = E_FAIL;
            bool appCurrentPresent = false;
            bool aliveAfterCanceledExit = false;
            bool quitPostedAfterCanceledExit = true;
            int closingCallsAfterCanceledExit = 0;
            int closedCallsAfterCanceledExit = -1;
            bool aliveAfterAllowedExit = true;
            bool quitPostedAfterAllowedExit = false;
            int closingCallsAfterAllowedExit = 0;
            int closedCallsAfterAllowedExit = 0;
        };
        auto result = std::make_shared<Result>();

        std::thread staThread([result]()
        {
            result->roInitHr = ::RoInitialize(RO_INIT_SINGLETHREADED);
            if (FAILED(result->roInitHr))
            {
                return;
            }
            auto uninitRo = wil::scope_exit([]() { ::RoUninitialize(); });

            auto dqc = ::Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
            auto shutdownDqc = wil::scope_exit([dqc]() { dqc->ShutdownQueue(); });

            auto xamlManager = xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();
            auto closeXamlManager = wil::scope_exit([xamlManager]() { delete xamlManager; });

            auto app = xaml::Application::Current;
            if (app == nullptr)
            {
                return;
            }
            result->appCurrentPresent = true;
            app->DispatcherShutdownMode = xaml::DispatcherShutdownMode::OnLastWindowClose;

            xaml::Window^ window = ref new xaml::Window();
            window->Activate();
            const HWND hwnd = GetClosingTestHwnd(window);

            struct State
            {
                bool shouldCancel = true;
                int closingCalls = 0;
                int closedCalls = 0;
            };
            auto state = std::make_shared<State>();

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++state->closingCalls;
                    args->Cancel = state->shouldCancel;
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++state->closedCalls;
                });

            auto cleanupWindow = wil::scope_exit([window, closingToken, closedToken, state]()
            {
                state->shouldCancel = false;
                window->Closing -= closingToken;
                window->Closed -= closedToken;
                window->Close();
                DrainMessagesCheckingForQuit();
            });

            // 1. Exit() while Closing sets Cancel=true keeps the window open and does NOT post WM_QUIT.
            app->Exit();

            result->aliveAfterCanceledExit = !!::IsWindow(hwnd);
            result->closingCallsAfterCanceledExit = state->closingCalls;
            result->closedCallsAfterCanceledExit = state->closedCalls;
            result->quitPostedAfterCanceledExit = DrainMessagesCheckingForQuit();

            // 2. Subsequent Exit() with Cancel=false closes the last window and posts WM_QUIT.
            state->shouldCancel = false;
            app->Exit();

            result->aliveAfterAllowedExit = !!::IsWindow(hwnd);
            result->closingCallsAfterAllowedExit = state->closingCalls;
            result->closedCallsAfterAllowedExit = state->closedCalls;
            result->quitPostedAfterAllowedExit = DrainMessagesCheckingForQuit();
        });
        staThread.join();

        VERIFY_SUCCEEDED(result->roInitHr);
        VERIFY_IS_TRUE(result->appCurrentPresent);
        VERIFY_IS_TRUE(result->aliveAfterCanceledExit);
        VERIFY_IS_FALSE(result->quitPostedAfterCanceledExit);
        VERIFY_ARE_EQUAL(1, result->closingCallsAfterCanceledExit);
        VERIFY_ARE_EQUAL(0, result->closedCallsAfterCanceledExit);
        VERIFY_IS_FALSE(result->aliveAfterAllowedExit);
        VERIFY_IS_TRUE(result->quitPostedAfterAllowedExit);
        VERIFY_ARE_EQUAL(2, result->closingCallsAfterAllowedExit);
        VERIFY_ARE_EQUAL(1, result->closedCallsAfterAllowedExit);
    }

    void WindowIntegrationTests::WindowClosingApplicationExitPostsQuitInOnExplicitShutdownMode()
    {
        TestCleanupWrapper cleanup;

        // Run on a dedicated STA thread with its own DXamlCore so Application::Current->Exit()
        // and WM_QUIT stay completely isolated from the TAEF test host UI thread.
        struct Result
        {
            HRESULT roInitHr = E_FAIL;
            bool appCurrentPresent = false;
            bool aliveAfterCanceledExit = false;
            bool quitPostedAfterCanceledExit = false;
            int closingCallsAfterCanceledExit = 0;
            int closedCallsAfterCanceledExit = -1;
            bool aliveAfterFinalClose = true;
            int closedCallsAfterFinalClose = 0;
        };
        auto result = std::make_shared<Result>();

        std::thread staThread([result]()
        {
            result->roInitHr = ::RoInitialize(RO_INIT_SINGLETHREADED);
            if (FAILED(result->roInitHr))
            {
                return;
            }
            auto uninitRo = wil::scope_exit([]() { ::RoUninitialize(); });

            auto dqc = ::Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
            auto shutdownDqc = wil::scope_exit([dqc]() { dqc->ShutdownQueue(); });

            auto xamlManager = xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();
            auto closeXamlManager = wil::scope_exit([xamlManager]() { delete xamlManager; });

            auto app = xaml::Application::Current;
            if (app == nullptr)
            {
                return;
            }
            result->appCurrentPresent = true;
            app->DispatcherShutdownMode = xaml::DispatcherShutdownMode::OnExplicitShutdown;

            xaml::Window^ window = ref new xaml::Window();
            window->Activate();
            const HWND hwnd = GetClosingTestHwnd(window);

            struct State
            {
                bool shouldCancel = true;
                int closingCalls = 0;
                int closedCalls = 0;
            };
            auto state = std::make_shared<State>();

            auto closingToken = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [state](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++state->closingCalls;
                    args->Cancel = state->shouldCancel;
                });

            auto closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++state->closedCalls;
                });

            auto cleanupWindow = wil::scope_exit([window, closingToken, closedToken, state]()
            {
                state->shouldCancel = false;
                window->Closing -= closingToken;
                window->Closed -= closedToken;
                window->Close();
                DrainMessagesCheckingForQuit();
            });

            // In OnExplicitShutdown mode, Cancel=true still prevents Window.Close() and suppresses Closed,
            // while Application.Exit() unconditionally posts WM_QUIT.
            app->Exit();

            result->aliveAfterCanceledExit = !!::IsWindow(hwnd);
            result->closingCallsAfterCanceledExit = state->closingCalls;
            result->closedCallsAfterCanceledExit = state->closedCalls;
            result->quitPostedAfterCanceledExit = DrainMessagesCheckingForQuit();

            // Cleanly close the window before tearing down the thread's WindowsXamlManager.
            state->shouldCancel = false;
            window->Close();
            result->aliveAfterFinalClose = !!::IsWindow(hwnd);
            result->closedCallsAfterFinalClose = state->closedCalls;
        });
        staThread.join();

        VERIFY_SUCCEEDED(result->roInitHr);
        VERIFY_IS_TRUE(result->appCurrentPresent);
        VERIFY_IS_TRUE(result->aliveAfterCanceledExit);
        VERIFY_IS_TRUE(result->quitPostedAfterCanceledExit);
        VERIFY_ARE_EQUAL(1, result->closingCallsAfterCanceledExit);
        VERIFY_ARE_EQUAL(0, result->closedCallsAfterCanceledExit);
        VERIFY_IS_FALSE(result->aliveAfterFinalClose);
        VERIFY_ARE_EQUAL(1, result->closedCallsAfterFinalClose);
    }

} } } } } }
#endif // MUX_PRERELEASE
