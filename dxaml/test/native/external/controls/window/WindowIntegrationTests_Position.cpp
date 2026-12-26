// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>
#include <cmath>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#ifdef MUX_PRERELEASE
namespace
{
    HWND GetWindowHwnd(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> native;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&native)));
        HWND hwnd{};
        VERIFY_SUCCEEDED(native->get_WindowHandle(&hwnd));
        VERIFY_IS_NOT_NULL(hwnd);
        return hwnd;
    }

    double GetWindowScale(HWND hwnd)
    {
        return static_cast<double>(::GetDpiForWindow(hwnd)) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
    }

    RECT GetOuterRect(HWND hwnd)
    {
        RECT rect{};
        VERIFY_IS_TRUE(::GetWindowRect(hwnd, &rect) != 0);
        return rect;
    }

    void VerifyNear(double expected, double actual, double tolerance, PCWSTR label)
    {
        const double diff = std::abs(expected - actual);
        wchar_t msg[256]{};
        swprintf_s(msg, L"%s: expected %.2f, actual %.2f (diff %.2f > tol %.2f)", label, expected, actual, diff, tolerance);
        VERIFY_IS_LESS_THAN_OR_EQUAL(diff, tolerance, msg);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    void WindowIntegrationTests::WindowLeftTopPreAndPostActivation()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            hwnd = GetWindowHwnd(window.get());

            // Default before Activate() is NaN (auto/unspecified).
            VERIFY_IS_TRUE(std::isnan(window->Left));
            VERIFY_IS_TRUE(std::isnan(window->Top));

            // Setting before Activate() round-trips immediately.
            window->Width = 420.0;
            window->Height = 300.0;
            window->Left = 120.0;
            window->Top = 90.0;
            VERIFY_ARE_EQUAL(120.0, window->Left);
            VERIFY_ARE_EQUAL(90.0, window->Top);

            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double scale = GetWindowScale(hwnd);
            const RECT rect = GetOuterRect(hwnd);
            const int expectedX = static_cast<int>(std::llround(120.0 * scale));
            const int expectedY = static_cast<int>(std::llround(90.0 * scale));

            VerifyNear(static_cast<double>(expectedX), static_cast<double>(rect.left), 2.0, L"Pre-activate physical Left");
            VerifyNear(static_cast<double>(expectedY), static_cast<double>(rect.top), 2.0, L"Pre-activate physical Top");
            VerifyNear(120.0, window->Left, 2.0, L"Post-activate DIP Left");
            VerifyNear(90.0, window->Top, 2.0, L"Post-activate DIP Top");

            // Post-activation move.
            window->Left = 210.0;
            window->Top = 150.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double scale = GetWindowScale(hwnd);
            const RECT rect = GetOuterRect(hwnd);
            const int expectedX = static_cast<int>(std::llround(210.0 * scale));
            const int expectedY = static_cast<int>(std::llround(150.0 * scale));

            VerifyNear(static_cast<double>(expectedX), static_cast<double>(rect.left), 2.0, L"Post-activate physical Left");
            VerifyNear(static_cast<double>(expectedY), static_cast<double>(rect.top), 2.0, L"Post-activate physical Top");
            VerifyNear(210.0, window->Left, 2.0, L"Updated DIP Left");
            VerifyNear(150.0, window->Top, 2.0, L"Updated DIP Top");
        });
    }

    void WindowIntegrationTests::WindowLeftTopSetInMarkup()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  Width='400' Height='280' Left='140' Top='110' WindowStartupLocation='Manual'>"
                L"  <Grid x:Name='rootGrid'/>"
                L"</Window>")));
            hwnd = GetWindowHwnd(window.get());

            VERIFY_ARE_EQUAL(140.0, window->Left);
            VERIFY_ARE_EQUAL(110.0, window->Top);
            VERIFY_ARE_EQUAL(xaml::WindowStartupLocation::Manual, window->WindowStartupLocation);

            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double scale = GetWindowScale(hwnd);
            const RECT rect = GetOuterRect(hwnd);
            VerifyNear(std::round(140.0 * scale), static_cast<double>(rect.left), 2.0, L"Markup physical Left");
            VerifyNear(std::round(110.0 * scale), static_cast<double>(rect.top), 2.0, L"Markup physical Top");
            VerifyNear(140.0, window->Left, 2.0, L"Markup DIP Left");
            VerifyNear(110.0, window->Top, 2.0, L"Markup DIP Top");
        });
    }

    void WindowIntegrationTests::WindowLeftTopNaNAndInfinityValidation()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());

            const double posInf = std::numeric_limits<double>::infinity();
            const double negInf = -std::numeric_limits<double>::infinity();
            const double nanVal = std::numeric_limits<double>::quiet_NaN();

            VERIFY_THROWS_WINRT(window->Left = posInf, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window->Left = negInf, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window->Top = posInf, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window->Top = negInf, Platform::InvalidArgumentException^);

            // NaN resets pending position before activation.
            window->Left = 180.0;
            window->Top = 130.0;
            VERIFY_ARE_EQUAL(180.0, window->Left);
            VERIFY_ARE_EQUAL(130.0, window->Top);

            window->Left = nanVal;
            window->Top = nanVal;
            VERIFY_IS_TRUE(std::isnan(window->Left));
            VERIFY_IS_TRUE(std::isnan(window->Top));

            window->Width = 360.0;
            window->Height = 240.0;
            window->Left = 160.0;
            window->Top = 120.0;
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double nanVal = std::numeric_limits<double>::quiet_NaN();
            const double beforeLeft = window->Left;
            const double beforeTop = window->Top;

            // NaN after activation is a safe no-op.
            window->Left = nanVal;
            window->Top = nanVal;
            VERIFY_IS_FALSE(std::isnan(window->Left));
            VERIFY_IS_FALSE(std::isnan(window->Top));
            VerifyNear(beforeLeft, window->Left, 2.0, L"NaN no-op Left");
            VerifyNear(beforeTop, window->Top, 2.0, L"NaN no-op Top");
        });
    }

    void WindowIntegrationTests::WindowLeftTopNegativeCoordinates()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            hwnd = GetWindowHwnd(window.get());
            window->Width = 400.0;
            window->Height = 300.0;
            window->Left = 100.0;
            window->Top = 100.0;
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->Left = -60.0;
            window->Top = -30.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double scale = GetWindowScale(hwnd);
            const RECT rect = GetOuterRect(hwnd);
            VerifyNear(std::round(-60.0 * scale), static_cast<double>(rect.left), 2.0, L"Negative physical Left");
            VerifyNear(std::round(-30.0 * scale), static_cast<double>(rect.top), 2.0, L"Negative physical Top");
            VerifyNear(-60.0, window->Left, 2.0, L"Negative DIP Left");
            VerifyNear(-30.0, window->Top, 2.0, L"Negative DIP Top");
        });
    }

    void WindowIntegrationTests::WindowLeftTopClosedRoundTrip()
    {
        TestCleanupWrapper cleanup;
        xaml::Window^ window = nullptr;
        double closedLeft = 0.0;
        double closedTop = 0.0;

        RunOnUIThread([&]()
        {
            window = ref new xaml::Window();
            window->Width = 360.0;
            window->Height = 260.0;
            window->Left = 130.0;
            window->Top = 95.0;
            window->WindowStartupLocation = xaml::WindowStartupLocation::CenterScreen;
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            closedLeft = window->Left;
            closedTop = window->Top;
            window->Close();

            VerifyNear(closedLeft, window->Left, 2.0, L"Closed retained Left");
            VerifyNear(closedTop, window->Top, 2.0, L"Closed retained Top");
            VERIFY_ARE_EQUAL(xaml::WindowStartupLocation::CenterScreen, window->WindowStartupLocation);

            // Round-trip new values after Close().
            window->Left = 333.0;
            window->Top = 222.0;
            window->WindowStartupLocation = xaml::WindowStartupLocation::CenterOwner;
            VERIFY_ARE_EQUAL(333.0, window->Left);
            VERIFY_ARE_EQUAL(222.0, window->Top);
            VERIFY_ARE_EQUAL(xaml::WindowStartupLocation::CenterOwner, window->WindowStartupLocation);

            // Infinity is still rejected after Close().
            VERIFY_THROWS_WINRT(window->Left = std::numeric_limits<double>::infinity(), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window->Top = -std::numeric_limits<double>::infinity(), Platform::InvalidArgumentException^);
        });
    }

    void WindowIntegrationTests::WindowLeftTopDeferredAcrossPresenterSwap()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            hwnd = GetWindowHwnd(window.get());
            window->Width = 420.0;
            window->Height = 300.0;
            window->Left = 100.0;
            window->Top = 80.0;
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->AppWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // While in FullScreen, Left/Top should report the tracked restored position.
            VerifyNear(100.0, window->Left, 2.0, L"Tracked Left in FullScreen");
            VerifyNear(80.0, window->Top, 2.0, L"Tracked Top in FullScreen");

            // Setting Left/Top in FullScreen defers until Overlapped presenter returns.
            window->Left = 220.0;
            window->Top = 140.0;
            VERIFY_ARE_EQUAL(220.0, window->Left);
            VERIFY_ARE_EQUAL(140.0, window->Top);

            window->AppWindow->SetPresenter(AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double scale = GetWindowScale(hwnd);
            const RECT rect = GetOuterRect(hwnd);
            VerifyNear(std::round(220.0 * scale), static_cast<double>(rect.left), 2.0, L"Deferred physical Left after presenter restore");
            VerifyNear(std::round(140.0 * scale), static_cast<double>(rect.top), 2.0, L"Deferred physical Top after presenter restore");
            VerifyNear(220.0, window->Left, 2.0, L"Deferred DIP Left after presenter restore");
            VerifyNear(140.0, window->Top, 2.0, L"Deferred DIP Top after presenter restore");
        });
    }

    void WindowIntegrationTests::WindowStartupLocationCenterScreen()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  Width='420' Height='300' WindowStartupLocation='CenterScreen'>"
                L"  <Grid/>"
                L"</Window>")));
            hwnd = GetWindowHwnd(window.get());

            VERIFY_ARE_EQUAL(xaml::WindowStartupLocation::CenterScreen, window->WindowStartupLocation);
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const RECT rect = GetOuterRect(hwnd);
            const int winW = rect.right - rect.left;
            const int winH = rect.bottom - rect.top;

            HMONITOR monitor = ::MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            VERIFY_IS_TRUE(::GetMonitorInfoW(monitor, &mi) != 0);

            int expectedX = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - winW) / 2;
            int expectedY = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - winH) / 2;
            if (expectedX + winW > mi.rcWork.right) expectedX = mi.rcWork.right - winW;
            if (expectedX < mi.rcWork.left) expectedX = mi.rcWork.left;
            if (expectedY + winH > mi.rcWork.bottom) expectedY = mi.rcWork.bottom - winH;
            if (expectedY < mi.rcWork.top) expectedY = mi.rcWork.top;

            VerifyNear(static_cast<double>(expectedX), static_cast<double>(rect.left), 3.0, L"CenterScreen X");
            VerifyNear(static_cast<double>(expectedY), static_cast<double>(rect.top), 3.0, L"CenterScreen Y");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(rect.top, mi.rcWork.top);
        });
    }

    void WindowIntegrationTests::WindowStartupLocationCenterOwnerAndFallback()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser ownerWindow;
        WindowAutoCloser childWindow;
        WindowAutoCloser unownedWindow;
        HWND ownerHwnd = nullptr;
        HWND childHwnd = nullptr;
        HWND unownedHwnd = nullptr;

        RunOnUIThread([&]()
        {
            ownerWindow.Attach(ref new xaml::Window());
            ownerHwnd = GetWindowHwnd(ownerWindow.get());
            ownerWindow->Width = 520.0;
            ownerWindow->Height = 380.0;
            ownerWindow->Left = 80.0;
            ownerWindow->Top = 60.0;
            ownerWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            childWindow.Attach(ref new xaml::Window());
            childHwnd = GetWindowHwnd(childWindow.get());
            ::SetWindowLongPtrW(childHwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(ownerHwnd));

            childWindow->Width = 260.0;
            childWindow->Height = 180.0;
            childWindow->WindowStartupLocation = xaml::WindowStartupLocation::CenterOwner;
            childWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const RECT ownerRect = GetOuterRect(ownerHwnd);
            const RECT childRect = GetOuterRect(childHwnd);
            const int childW = childRect.right - childRect.left;
            const int childH = childRect.bottom - childRect.top;

            HMONITOR ownerMonitor = ::MonitorFromWindow(ownerHwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            VERIFY_IS_TRUE(::GetMonitorInfoW(ownerMonitor, &mi) != 0);

            int expectedX = ownerRect.left + ((ownerRect.right - ownerRect.left) - childW) / 2;
            int expectedY = ownerRect.top + ((ownerRect.bottom - ownerRect.top) - childH) / 2;
            if (expectedX + childW > mi.rcWork.right) expectedX = mi.rcWork.right - childW;
            if (expectedX < mi.rcWork.left) expectedX = mi.rcWork.left;
            if (expectedY + childH > mi.rcWork.bottom) expectedY = mi.rcWork.bottom - childH;
            if (expectedY < mi.rcWork.top) expectedY = mi.rcWork.top;

            VerifyNear(static_cast<double>(expectedX), static_cast<double>(childRect.left), 3.0, L"CenterOwner X");
            VerifyNear(static_cast<double>(expectedY), static_cast<double>(childRect.top), 3.0, L"CenterOwner Y");
        });

        // Unowned CenterOwner falls back to CenterScreen.
        RunOnUIThread([&]()
        {
            unownedWindow.Attach(ref new xaml::Window());
            unownedHwnd = GetWindowHwnd(unownedWindow.get());
            unownedWindow->Width = 360.0;
            unownedWindow->Height = 240.0;
            unownedWindow->WindowStartupLocation = xaml::WindowStartupLocation::CenterOwner;
            unownedWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const RECT rect = GetOuterRect(unownedHwnd);
            const int winW = rect.right - rect.left;
            const int winH = rect.bottom - rect.top;

            HMONITOR monitor = ::MonitorFromWindow(unownedHwnd, MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            VERIFY_IS_TRUE(::GetMonitorInfoW(monitor, &mi) != 0);

            int expectedX = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - winW) / 2;
            int expectedY = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - winH) / 2;
            if (expectedX + winW > mi.rcWork.right) expectedX = mi.rcWork.right - winW;
            if (expectedX < mi.rcWork.left) expectedX = mi.rcWork.left;
            if (expectedY + winH > mi.rcWork.bottom) expectedY = mi.rcWork.bottom - winH;
            if (expectedY < mi.rcWork.top) expectedY = mi.rcWork.top;

            VerifyNear(static_cast<double>(expectedX), static_cast<double>(rect.left), 3.0, L"CenterOwner unowned fallback X");
            VerifyNear(static_cast<double>(expectedY), static_cast<double>(rect.top), 3.0, L"CenterOwner unowned fallback Y");
        });
    }

} } } } } }
#endif // MUX_PRERELEASE
