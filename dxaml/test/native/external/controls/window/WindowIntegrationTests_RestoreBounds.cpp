// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <SafeEventRegistration.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#ifdef MUX_PRERELEASE
namespace
{
    HWND GetHwndForRestoreBounds(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> native;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&native)));
        HWND hwnd{};
        VERIFY_SUCCEEDED(native->get_WindowHandle(&hwnd));
        VERIFY_IS_TRUE(hwnd != nullptr);
        return hwnd;
    }

    double GetWindowDpiScale(HWND hwnd)
    {
        const UINT dpi = ::GetDpiForWindow(hwnd);
        VERIFY_IS_TRUE(dpi > 0);
        return static_cast<double>(dpi) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
    }

    wf::Rect GetExpectedOuterRectInDips(HWND hwnd)
    {
        RECT rect{};
        VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &rect));
        const double scale = GetWindowDpiScale(hwnd);
        return wf::Rect(
            static_cast<float>(rect.left / scale),
            static_cast<float>(rect.top / scale),
            static_cast<float>((rect.right - rect.left) / scale),
            static_cast<float>((rect.bottom - rect.top) / scale));
    }

    void VerifyRectNear(const wf::Rect& actual, const wf::Rect& expected, float tolerance = 1.5f)
    {
        LOG_OUTPUT(L"RestoreBounds actual=(%.2f, %.2f, %.2f, %.2f) expected=(%.2f, %.2f, %.2f, %.2f)",
            actual.X, actual.Y, actual.Width, actual.Height,
            expected.X, expected.Y, expected.Width, expected.Height);

        VERIFY_IS_TRUE(std::fabs(actual.X - expected.X) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(actual.Y - expected.Y) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(actual.Width - expected.Width) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(actual.Height - expected.Height) <= tolerance);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window
{
    void WindowIntegrationTests::RestoreBoundsNormalAndMoveResize()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForRestoreBounds(window.get());

            // WinUI creates the top-level HWND in the constructor, so RestoreBounds is valid
            // even before Activate() and reflects pre-activation MoveAndResize.
            const wf::Rect initialBounds = window->RestoreBounds;
            VERIFY_IS_TRUE(initialBounds.Width > 0.0f);
            VERIFY_IS_TRUE(initialBounds.Height > 0.0f);

            window->AppWindow->MoveAndResize({ 120, 110, 620, 440 });
            const wf::Rect preActivateBounds = window->RestoreBounds;
            VerifyRectNear(preActivateBounds, GetExpectedOuterRectInDips(hwnd));

            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));

            // Move only
            window->AppWindow->Move({ 210, 160 });
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));

            // Resize via AppWindow
            window->AppWindow->Resize({ 700, 500 });
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));

            // Resize via Window.Width / Window.Height
            window->Width = 500.0;
            window->Height = 360.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));
        });
    }

    void WindowIntegrationTests::RestoreBoundsMaximizedReturnsNormalBounds()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        wf::Rect normalBounds{};

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForRestoreBounds(window.get());
            window->AppWindow->MoveAndResize({ 140, 120, 600, 420 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            normalBounds = window->RestoreBounds;
            VerifyRectNear(normalBounds, GetExpectedOuterRectInDips(hwnd));

            auto presenter = safe_cast<ixp::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenter->Maximize();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsZoomed(hwnd));
            const wf::Rect liveMaximized = GetExpectedOuterRectInDips(hwnd);
            VERIFY_IS_TRUE(liveMaximized.Width > normalBounds.Width + 20.0f);

            // RestoreBounds must report the pre-maximize normal bounds, not the maximized bounds.
            VerifyRectNear(window->RestoreBounds, normalBounds);

            auto presenter = safe_cast<ixp::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenter->Restore();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(!!::IsZoomed(hwnd));
            VerifyRectNear(window->RestoreBounds, normalBounds);
            VerifyRectNear(GetExpectedOuterRectInDips(hwnd), normalBounds);
        });
    }

    void WindowIntegrationTests::RestoreBoundsMinimizedFromNormalAndMaximized()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        wf::Rect normalBounds{};

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForRestoreBounds(window.get());
            window->AppWindow->MoveAndResize({ 150, 130, 580, 400 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            normalBounds = window->RestoreBounds;
            VerifyRectNear(normalBounds, GetExpectedOuterRectInDips(hwnd));

            // Minimize from Normal state
            auto presenter = safe_cast<ixp::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenter->Minimize();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsIconic(hwnd));
            const wf::Rect minimizedRestoreBounds = window->RestoreBounds;
            VERIFY_IS_TRUE(minimizedRestoreBounds.X > -10000.0f);
            VERIFY_IS_TRUE(minimizedRestoreBounds.Y > -10000.0f);
            VerifyRectNear(minimizedRestoreBounds, normalBounds);

            // Restore, then Maximize, then Minimize from Maximized
            auto presenter = safe_cast<ixp::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenter->Restore();
            presenter->Maximize();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsZoomed(hwnd));
            auto presenter = safe_cast<ixp::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenter->Minimize();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsIconic(hwnd));
            // Must still return normalBounds, not maximized bounds and not (-32000, -32000).
            VerifyRectNear(window->RestoreBounds, normalBounds);
        });
    }

    void WindowIntegrationTests::RestoreBoundsToolWindowStyleMatchesScreenCoordinates()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForRestoreBounds(window.get());
            window->AppWindow->MoveAndResize({ 160, 140, 540, 380 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Standard top-level window (WS_EX_TOOLWINDOW clear): workspace-to-screen offset applied.
            const LONG_PTR exStyle = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            VERIFY_ARE_EQUAL(0, exStyle & WS_EX_TOOLWINDOW);
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));

            // Add WS_EX_TOOLWINDOW: GetWindowPlacement returns screen coordinates directly.
            ::SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle | WS_EX_TOOLWINDOW);
            ::SetWindowPos(hwnd, nullptr, 180, 150, 540, 380, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const LONG_PTR exStyle = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            VERIFY_ARE_NOT_EQUAL(0, exStyle & WS_EX_TOOLWINDOW);
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));
        });
    }

    void WindowIntegrationTests::RestoreBoundsDuringClosedAndAfterClose()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        wf::Rect normalBounds{};
        wf::Rect boundsDuringClosed{};
        bool closedInvoked = false;

        auto closedReg = CreateSafeEventRegistration(xaml::Window, Closed);

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForRestoreBounds(window.get());
            window->AppWindow->MoveAndResize({ 130, 125, 560, 410 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            normalBounds = window->RestoreBounds;
            closedReg.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    closedInvoked = true;
                    boundsDuringClosed = window->RestoreBounds;
                }));

            // Maximize before closing to verify Closed handler still observes normal RestoreBounds.
            auto presenter = safe_cast<ixp::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenter->Maximize();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsZoomed(hwnd));
            window->Close();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(closedInvoked);
            VerifyRectNear(boundsDuringClosed, normalBounds);

            // After Close() completes, RestoreBounds fails with E_INVALID_OPERATION (matching Window.Bounds).
            bool threwExpected = false;
            try
            {
                const wf::Rect unused = window->RestoreBounds;
                (void)unused;
            }
            catch (Platform::COMException^ ex)
            {
                VERIFY_ARE_EQUAL(HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION), ex->HResult);
                threwExpected = true;
            }
            VERIFY_IS_TRUE(threwExpected);
        });
    }
} } } } } }
#endif // MUX_PRERELEASE
