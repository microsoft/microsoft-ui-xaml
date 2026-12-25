// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>

#include <string>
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

            std::vector<std::wstring> events;
            bool defaultCancelWasFalse = false;
            bool senderMatchedWindow = false;

            window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^ sender, xaml::WindowClosingEventArgs^ args)
                {
                    events.push_back(L"Closing");
                    defaultCancelWasFalse = !args->Cancel;
                    senderMatchedWindow = (sender == window.get());
                });

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    events.push_back(L"Closed");
                });

            window->Close();

            VERIFY_ARE_EQUAL(static_cast<size_t>(2), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing"), events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closed"), events[1]);
            VERIFY_IS_TRUE(defaultCancelWasFalse);
            VERIFY_IS_TRUE(senderMatchedWindow);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingCancelPreventsCloseAndAllowsSubsequentClose()
    {
        TestCleanupWrapper cleanup;
        bool shouldCancel = true;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            auto resetCancel = wil::scope_exit([&]() { shouldCancel = false; });
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            std::vector<std::wstring> events;

            window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    VERIFY_IS_FALSE(args->Cancel);
                    events.push_back(shouldCancel ? L"Closing:Cancel" : L"Closing:Allow");
                    args->Cancel = shouldCancel;
                });

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    events.push_back(L"Closed");
                });

            // First Close() is canceled by Closing handler.
            window->Close();

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), events[0]);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // Window remains functional after canceled close.
            window->Title = L"Still Alive";
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(window->Title, L"Still Alive"));

            // Subsequent Close() with Cancel == false fires Closing -> Closed and closes the window.
            shouldCancel = false;
            window->Close();

            VERIFY_ARE_EQUAL(static_cast<size_t>(3), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Allow"), events[1]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closed"), events[2]);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingWmCloseTriggersCancelableAndNonCanceledClose()
    {
        TestCleanupWrapper cleanup;
        bool shouldCancel = true;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            auto resetCancel = wil::scope_exit([&]() { shouldCancel = false; });
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            std::vector<std::wstring> events;

            window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    events.push_back(shouldCancel ? L"Closing:Cancel" : L"Closing:Allow");
                    args->Cancel = shouldCancel;
                });

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    events.push_back(L"Closed");
                });

            // WM_CLOSE canceled by Window.Closing keeps the window open and suppresses Closed.
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), events[0]);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // WM_CLOSE allowed by Window.Closing fires Closing -> Closed and destroys the window.
            shouldCancel = false;
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(3), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Cancel"), events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closing:Allow"), events[1]);
            VERIFY_ARE_EQUAL(std::wstring(L"Closed"), events[2]);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingAppWindowClosingInteractionOnWmClose()
    {
        TestCleanupWrapper cleanup;
        bool cancelInAppWindow = true;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            auto resetCancel = wil::scope_exit([&]() { cancelInAppWindow = false; });
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            std::vector<std::wstring> events;

            window->AppWindow->Closing += ref new wf::TypedEventHandler<
                ::Microsoft::UI::Windowing::AppWindow^,
                ::Microsoft::UI::Windowing::AppWindowClosingEventArgs^>(
                [&](::Microsoft::UI::Windowing::AppWindow^, ::Microsoft::UI::Windowing::AppWindowClosingEventArgs^ args)
                {
                    events.push_back(cancelInAppWindow ? L"AppWindow.Closing:Cancel" : L"AppWindow.Closing:Allow");
                    args->Cancel = cancelInAppWindow;
                });

            window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^, xaml::WindowClosingEventArgs^)
                {
                    events.push_back(L"Window.Closing");
                });

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    events.push_back(L"Window.Closed");
                });

            // When AppWindow.Closing cancels WM_CLOSE, neither Window.Closing nor Window.Closed fires.
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"AppWindow.Closing:Cancel"), events[0]);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // When AppWindow.Closing allows WM_CLOSE, order is AppWindow.Closing -> Window.Closing -> Window.Closed.
            events.clear();
            cancelInAppWindow = false;
            ::SendMessageW(hwnd, WM_CLOSE, 0, 0);

            VERIFY_ARE_EQUAL(static_cast<size_t>(3), events.size());
            VERIFY_ARE_EQUAL(std::wstring(L"AppWindow.Closing:Allow"), events[0]);
            VERIFY_ARE_EQUAL(std::wstring(L"Window.Closing"), events[1]);
            VERIFY_ARE_EQUAL(std::wstring(L"Window.Closed"), events[2]);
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

            int firstHandlerCalls = 0;
            int secondHandlerCalls = 0;
            bool secondSawCancelTrue = false;
            int closedCalls = 0;

            auto token1 = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++firstHandlerCalls;
                    args->Cancel = true;
                });

            auto token2 = window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++secondHandlerCalls;
                    if (firstHandlerCalls == 1)
                    {
                        secondSawCancelTrue = args->Cancel;
                    }
                });

            auto cleanupTokens = wil::scope_exit([&]()
            {
                window->Closing -= token1;
                window->Closing -= token2;
            });

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++closedCalls;
                });

            // Both handlers receive the same WindowClosingEventArgs; handler 1 sets Cancel = true, handler 2 observes it.
            window->Close();

            VERIFY_ARE_EQUAL(1, firstHandlerCalls);
            VERIFY_ARE_EQUAL(1, secondHandlerCalls);
            VERIFY_IS_TRUE(secondSawCancelTrue);
            VERIFY_ARE_EQUAL(0, closedCalls);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // Unsubscribe handler 1; next Close() invokes only handler 2 (which leaves Cancel == false) and closes.
            window->Closing -= token1;
            window->Close();

            VERIFY_ARE_EQUAL(1, firstHandlerCalls);
            VERIFY_ARE_EQUAL(2, secondHandlerCalls);
            VERIFY_ARE_EQUAL(1, closedCalls);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));

            // Removing the remaining token after close is safe.
            window->Closing -= token2;
            cleanupTokens.release();
        });
    }

    void WindowIntegrationTests::WindowClosingReentrantCloseIsSafeNoOp()
    {
        TestCleanupWrapper cleanup;
        bool shouldCancel = true;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            auto resetCancel = wil::scope_exit([&]() { shouldCancel = false; });
            window.Attach(ref new xaml::Window());
            window->Activate();

            const HWND hwnd = GetClosingTestHwnd(window.get());
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            int closingCalls = 0;
            int closedCalls = 0;
            bool closedFiredDuringClosing = false;

            window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                [&](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                {
                    ++closingCalls;
                    const int closedBefore = closedCalls;
                    // Re-entrant Close() must be a no-op while m_bIsClosing is true.
                    window->Close();
                    if (closedCalls != closedBefore)
                    {
                        closedFiredDuringClosing = true;
                    }
                    args->Cancel = shouldCancel;
                });

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++closedCalls;
                });

            // Re-entrant Close() while canceling: no recursion, no Closed, window stays open.
            window->Close();

            VERIFY_ARE_EQUAL(1, closingCalls);
            VERIFY_ARE_EQUAL(0, closedCalls);
            VERIFY_IS_FALSE(closedFiredDuringClosing);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));

            // Re-entrant Close() while allowing close: no recursion, Closed fires once after Closing returns.
            shouldCancel = false;
            window->Close();

            VERIFY_ARE_EQUAL(2, closingCalls);
            VERIFY_ARE_EQUAL(1, closedCalls);
            VERIFY_IS_FALSE(closedFiredDuringClosing);
            VERIFY_IS_FALSE(!!::IsWindow(hwnd));
        });
    }

    void WindowIntegrationTests::WindowClosingClosedHandledBackwardsCompatibility()
    {
        TestCleanupWrapper cleanup;

        // Case 1: No Window.Closing subscribers; Window.Closed Handled = true cancels close.
        {
            bool handleClosed = true;
            WindowAutoCloser window;
            RunOnUIThread([&]()
            {
                auto resetHandled = wil::scope_exit([&]() { handleClosed = false; });
                window.Attach(ref new xaml::Window());
                window->Activate();

                const HWND hwnd = GetClosingTestHwnd(window.get());
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                int closedCalls = 0;

                window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                    [&](Platform::Object^, xaml::WindowEventArgs^ args)
                    {
                        ++closedCalls;
                        args->Handled = handleClosed;
                    });

                window->Close();
                VERIFY_ARE_EQUAL(1, closedCalls);
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                handleClosed = false;
                window->Close();
                VERIFY_ARE_EQUAL(2, closedCalls);
                VERIFY_IS_FALSE(!!::IsWindow(hwnd));
            });
        }

        // Case 2: Window.Closing subscriber leaves Cancel = false; Window.Closed Handled = true still cancels close.
        {
            bool handleClosed = true;
            WindowAutoCloser window;
            RunOnUIThread([&]()
            {
                auto resetHandled = wil::scope_exit([&]() { handleClosed = false; });
                window.Attach(ref new xaml::Window());
                window->Activate();

                const HWND hwnd = GetClosingTestHwnd(window.get());
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                std::vector<std::wstring> events;

                window->Closing += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowClosingEventArgs^>(
                    [&](Platform::Object^, xaml::WindowClosingEventArgs^ args)
                    {
                        VERIFY_IS_FALSE(args->Cancel);
                        events.push_back(L"Closing");
                    });

                window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                    [&](Platform::Object^, xaml::WindowEventArgs^ args)
                    {
                        events.push_back(handleClosed ? L"Closed:Handled" : L"Closed:Allow");
                        args->Handled = handleClosed;
                    });

                window->Close();
                VERIFY_ARE_EQUAL(static_cast<size_t>(2), events.size());
                VERIFY_ARE_EQUAL(std::wstring(L"Closing"), events[0]);
                VERIFY_ARE_EQUAL(std::wstring(L"Closed:Handled"), events[1]);
                VERIFY_IS_TRUE(!!::IsWindow(hwnd));

                handleClosed = false;
                window->Close();
                VERIFY_ARE_EQUAL(static_cast<size_t>(4), events.size());
                VERIFY_ARE_EQUAL(std::wstring(L"Closing"), events[2]);
                VERIFY_ARE_EQUAL(std::wstring(L"Closed:Allow"), events[3]);
                VERIFY_IS_FALSE(!!::IsWindow(hwnd));
            });
        }
    }

} } } } } }
#endif // MUX_PRERELEASE
