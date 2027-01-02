// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <SafeEventRegistration.h>
#include <microsoft.ui.xaml.window.h>
#include <dwmapi.h>
#include <wil/resource.h>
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

    bool IsWindowArrangedForRestoreBounds(HWND hwnd)
    {
        using IsWindowArrangedFunction = BOOL(WINAPI*)(HWND);
        static const auto isWindowArranged = reinterpret_cast<IsWindowArrangedFunction>(
            ::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "IsWindowArranged"));
        VERIFY_IS_NOT_NULL(isWindowArranged);
        return !!isWindowArranged(hwnd);
    }

    struct RestoreBoundsSnappingScope
    {
        BOOL original{};

        RestoreBoundsSnappingScope()
        {
            VERIFY_IS_TRUE(!!::SystemParametersInfoW(SPI_GETWINARRANGING, 0, &original, 0));
            auto restoreOnFailure = wil::scope_exit([this]() { Restore(); });
            VERIFY_IS_TRUE(!!::SystemParametersInfoW(SPI_SETWINARRANGING, TRUE, nullptr, 0));
            BOOL actual{};
            VERIFY_IS_TRUE(!!::SystemParametersInfoW(SPI_GETWINARRANGING, 0, &actual, 0));
            VERIFY_IS_TRUE(!!actual);
            restoreOnFailure.release();
        }

        ~RestoreBoundsSnappingScope() noexcept
        {
            Restore();
        }

        void Restore() noexcept
        {
            if (!::SystemParametersInfoW(SPI_SETWINARRANGING, original, nullptr, 0))
            {
                LOG_OUTPUT(L"Could not restore snapping setting: %lu", ::GetLastError());
            }
        }
    };

    void SnapWindowToLeftHalf(HWND hwnd)
    {
        HMONITOR monitor = ::MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        VERIFY_IS_NOT_NULL(monitor);
        MONITORINFO monitorInfo{};
        monitorInfo.cbSize = sizeof(monitorInfo);
        VERIFY_IS_TRUE(!!::GetMonitorInfoW(monitor, &monitorInfo));

        RECT snap = monitorInfo.rcWork;
        snap.right = snap.left + (snap.right - snap.left) / 2;

        // Enter the native arranged state before sizing to the left-half snap target.
        ::DefWindowProcW(hwnd, WM_NCLBUTTONDBLCLK, HTTOP, 0);
        VERIFY_IS_TRUE(IsWindowArrangedForRestoreBounds(hwnd));
        VERIFY_SUCCEEDED(::DwmFlush());

        RECT outer{};
        VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &outer));
        RECT frame{};
        VERIFY_SUCCEEDED(::DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame)));

        VERIFY_IS_TRUE(!!::SetWindowPos(hwnd, nullptr,
            snap.left - (frame.left - outer.left),
            snap.top - (frame.top - outer.top),
            snap.right - snap.left + (frame.left - outer.left) + (outer.right - frame.right),
            snap.bottom - snap.top + (frame.top - outer.top) + (outer.bottom - frame.bottom),
            SWP_NOZORDER | SWP_NOACTIVATE));
        VERIFY_IS_TRUE(IsWindowArrangedForRestoreBounds(hwnd));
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

    void WindowIntegrationTests::RestoreBoundsSnappedReturnsNormalBounds()
    {
        TestCleanupWrapper cleanup;
        RestoreBoundsSnappingScope snapping;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        wf::Rect normalBounds{};

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForRestoreBounds(window.get());
            window->AppWindow->MoveAndResize({ 140, 120, 560, 400 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(IsWindowArrangedForRestoreBounds(hwnd));
            normalBounds = window->RestoreBounds;
            VerifyRectNear(normalBounds, GetExpectedOuterRectInDips(hwnd));

            SnapWindowToLeftHalf(hwnd);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(IsWindowArrangedForRestoreBounds(hwnd));
            const wf::Rect liveSnapped = GetExpectedOuterRectInDips(hwnd);
            VERIFY_IS_TRUE(std::fabs(liveSnapped.Height - normalBounds.Height) > 20.0f);

            // RestoreBounds must report the pre-snap normal bounds, not the snapped bounds.
            VerifyRectNear(window->RestoreBounds, normalBounds);

            ::ShowWindow(hwnd, SW_RESTORE);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(IsWindowArrangedForRestoreBounds(hwnd));
            VerifyRectNear(window->RestoreBounds, normalBounds);
            VerifyRectNear(GetExpectedOuterRectInDips(hwnd), normalBounds);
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

    void WindowIntegrationTests::RestoreBoundsSaveAndReopenRoundTrip()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser firstWindow;
        WindowAutoCloser secondWindow;
        HWND firstHwnd = nullptr;
        HWND secondHwnd = nullptr;
        wf::Rect savedBounds{};
        double savedScale = 0.0;
        RECT originalPhysicalRect{};
        bool closedInvoked = false;

        auto closedReg = CreateSafeEventRegistration(xaml::Window, Closed);

        RunOnUIThread([&]()
        {
            firstWindow.Attach(ref new xaml::Window());
            firstWindow->Content = ref new xaml_controls::Grid();
            firstHwnd = GetHwndForRestoreBounds(firstWindow.get());
            firstWindow->AppWindow->MoveAndResize({ 145, 135, 590, 415 });
            firstWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::GetWindowRect(firstHwnd, &originalPhysicalRect));
            closedReg.Attach(firstWindow.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    closedInvoked = true;
                    savedBounds = firstWindow->RestoreBounds;
                    savedScale = GetWindowDpiScale(firstHwnd);
                }));

            auto presenter = safe_cast<ixp::OverlappedPresenter^>(firstWindow->AppWindow->Presenter);
            presenter->Maximize();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            firstWindow->Close();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(closedInvoked);
            VERIFY_IS_TRUE(savedScale > 0.0);

            const ::Windows::Graphics::RectInt32 restoredPhysical{
                static_cast<int32_t>(std::lround(savedBounds.X * savedScale)),
                static_cast<int32_t>(std::lround(savedBounds.Y * savedScale)),
                static_cast<int32_t>(std::lround(savedBounds.Width * savedScale)),
                static_cast<int32_t>(std::lround(savedBounds.Height * savedScale))
            };

            secondWindow.Attach(ref new xaml::Window());
            secondWindow->Content = ref new xaml_controls::Grid();
            secondHwnd = GetHwndForRestoreBounds(secondWindow.get());
            secondWindow->AppWindow->MoveAndResize(restoredPhysical);
            secondWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            RECT reopenedPhysicalRect{};
            VERIFY_IS_TRUE(!!::GetWindowRect(secondHwnd, &reopenedPhysicalRect));
            VERIFY_IS_TRUE(std::abs(reopenedPhysicalRect.left - originalPhysicalRect.left) <= 2);
            VERIFY_IS_TRUE(std::abs(reopenedPhysicalRect.top - originalPhysicalRect.top) <= 2);
            VERIFY_IS_TRUE(std::abs((reopenedPhysicalRect.right - reopenedPhysicalRect.left) -
                (originalPhysicalRect.right - originalPhysicalRect.left)) <= 2);
            VERIFY_IS_TRUE(std::abs((reopenedPhysicalRect.bottom - reopenedPhysicalRect.top) -
                (originalPhysicalRect.bottom - originalPhysicalRect.top)) <= 2);
            VerifyRectNear(secondWindow->RestoreBounds, savedBounds);
        });
    }

    void WindowIntegrationTests::RestoreBoundsFullScreenReturnsNormalBounds()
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
            window->AppWindow->MoveAndResize({ 140, 125, 580, 410 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Move without resizing so OnMoved tracking is also exercised before entering FullScreen.
            window->AppWindow->Move({ 190, 155 });
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            normalBounds = window->RestoreBounds;
            VerifyRectNear(normalBounds, GetExpectedOuterRectInDips(hwnd));

            window->AppWindow->SetPresenter(ixp::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ixp::AppWindowPresenterKind::FullScreen, window->AppWindow->Presenter->Kind);
            const wf::Rect liveFullScreen = GetExpectedOuterRectInDips(hwnd);
            VERIFY_IS_TRUE(liveFullScreen.Width > normalBounds.Width + 20.0f);

            // RestoreBounds must report the pre-FullScreen normal outer rect (including origin),
            // not the live fullscreen rect that Windows writes into rcNormalPosition.
            VerifyRectNear(window->RestoreBounds, normalBounds);

            window->AppWindow->SetPresenter(ixp::AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ixp::AppWindowPresenterKind::Overlapped, window->AppWindow->Presenter->Kind);
            VerifyRectNear(window->RestoreBounds, normalBounds);

            window->AppWindow->MoveAndResize({ 120, 110, 640, 440 });
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));
        });
    }

    void WindowIntegrationTests::RestoreBoundsCompactOverlayReturnsNormalBounds()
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
            window->AppWindow->MoveAndResize({ 150, 130, 620, 430 });
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            normalBounds = window->RestoreBounds;
            VerifyRectNear(normalBounds, GetExpectedOuterRectInDips(hwnd));

            window->AppWindow->SetPresenter(ixp::AppWindowPresenterKind::CompactOverlay);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ixp::AppWindowPresenterKind::CompactOverlay, window->AppWindow->Presenter->Kind);
            const wf::Rect liveCompactOverlay = GetExpectedOuterRectInDips(hwnd);
            VERIFY_IS_TRUE(
                std::fabs(liveCompactOverlay.Width - normalBounds.Width) > 20.0f ||
                std::fabs(liveCompactOverlay.Height - normalBounds.Height) > 20.0f);

            // RestoreBounds must report the pre-CompactOverlay normal outer rect (including origin),
            // not the live PiP rect that Windows writes into rcNormalPosition.
            VerifyRectNear(window->RestoreBounds, normalBounds);

            window->AppWindow->SetPresenter(ixp::AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ixp::AppWindowPresenterKind::Overlapped, window->AppWindow->Presenter->Kind);
            VerifyRectNear(window->RestoreBounds, normalBounds);

            window->AppWindow->MoveAndResize({ 180, 140, 560, 390 });
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyRectNear(window->RestoreBounds, GetExpectedOuterRectInDips(hwnd));
        });
    }
} } } } } }
#endif // MUX_PRERELEASE
