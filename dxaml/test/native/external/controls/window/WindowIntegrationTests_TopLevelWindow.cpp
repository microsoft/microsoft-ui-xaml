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

    template <typename Func>
    void VerifyThrowsHResult(HRESULT expectedHr, Func&& fn)
    {
        HRESULT actualHr = S_OK;
        try
        {
            fn();
        }
        catch (Platform::Exception^ ex)
        {
            actualHr = ex->HResult;
        }
        VERIFY_ARE_EQUAL(expectedHr, actualHr);
    }

    template <typename Func>
    void VerifyThrows(Func&& fn)
    {
        bool threw = false;
        try
        {
            fn();
        }
        catch (Platform::Exception^)
        {
            threw = true;
        }
        VERIFY_IS_TRUE(threw);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    void WindowIntegrationTests::TopLevelWindowDefaultsAndRoundTrip()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());

            // Defaults before Activate()
            VERIFY_IS_TRUE(window->ShowInTaskbar);
            VERIFY_IS_FALSE(window->Topmost);
            VERIFY_IS_TRUE(window->ShowActivated);
            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);

            // Round-trip before Activate()
            window->ShowInTaskbar = false;
            VERIFY_IS_FALSE(window->ShowInTaskbar);
            window->ShowInTaskbar = true;
            VERIFY_IS_TRUE(window->ShowInTaskbar);

            window->Topmost = true;
            VERIFY_IS_TRUE(window->Topmost);
            window->Topmost = false;
            VERIFY_IS_FALSE(window->Topmost);

            window->ShowActivated = false;
            VERIFY_IS_FALSE(window->ShowActivated);
            window->ShowActivated = true;
            VERIFY_IS_TRUE(window->ShowActivated);

            window->WindowStyle = xaml::WindowStyle::ThreeDBorderWindow;
            VERIFY_ARE_EQUAL(xaml::WindowStyle::ThreeDBorderWindow, window->WindowStyle);
            window->WindowStyle = xaml::WindowStyle::ToolWindow;
            VERIFY_ARE_EQUAL(xaml::WindowStyle::ToolWindow, window->WindowStyle);
            window->WindowStyle = xaml::WindowStyle::None;
            VERIFY_ARE_EQUAL(xaml::WindowStyle::None, window->WindowStyle);
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);

            // Invalid WindowStyle values must return E_INVALIDARG
            VerifyThrowsHResult(E_INVALIDARG, [&]()
            {
                window->WindowStyle = static_cast<xaml::WindowStyle>(99);
            });
            VerifyThrowsHResult(E_INVALIDARG, [&]()
            {
                window->WindowStyle = static_cast<xaml::WindowStyle>(-1);
            });
            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);

            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Round-trip after Activate()
            window->WindowStyle = xaml::WindowStyle::ThreeDBorderWindow;
            VERIFY_ARE_EQUAL(xaml::WindowStyle::ThreeDBorderWindow, window->WindowStyle);
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);
        });
    }

    void WindowIntegrationTests::TopLevelWindowStyleWin32AndPresenterState()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // ToolWindow: sets WS_EX_TOOLWINDOW and disables min/max, then restores prior presenter state cleanly.
        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            // Customize IsMaximizable = false before entering ToolWindow so we verify exact restoration.
            presenter->IsMinimizable = true;
            presenter->IsMaximizable = false;
            VERIFY_ARE_EQUAL(0, static_cast<int>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW));

            window->WindowStyle = xaml::WindowStyle::ToolWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            VERIFY_ARE_EQUAL(xaml::WindowStyle::ToolWindow, window->WindowStyle);
            VERIFY_IS_TRUE((::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0);
            VERIFY_IS_FALSE(presenter->IsMinimizable);
            VERIFY_IS_FALSE(presenter->IsMaximizable);
            VERIFY_IS_TRUE(presenter->HasBorder);
            VERIFY_IS_TRUE(presenter->HasTitleBar);

            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);
            VERIFY_ARE_EQUAL(0, static_cast<int>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW));
            VERIFY_IS_TRUE(presenter->IsMinimizable);
            VERIFY_IS_FALSE(presenter->IsMaximizable);
            presenter->IsMaximizable = true;
        });

        // None: removes border and title bar via OverlappedPresenter, and resets AppWindow.TitleBar.ExtendsContentIntoTitleBar
        // when leaving None if the app did not explicitly enable Window.ExtendsContentIntoTitleBar.
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(window->AppWindow->TitleBar->ExtendsContentIntoTitleBar);
            window->WindowStyle = xaml::WindowStyle::None;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_ARE_EQUAL(xaml::WindowStyle::None, window->WindowStyle);
            VERIFY_IS_FALSE(presenter->HasBorder);
            VERIFY_IS_FALSE(presenter->HasTitleBar);

            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_TRUE(presenter->HasBorder);
            VERIFY_IS_TRUE(presenter->HasTitleBar);
            VERIFY_IS_FALSE(window->AppWindow->TitleBar->ExtendsContentIntoTitleBar);

            // If the app explicitly enables Window.ExtendsContentIntoTitleBar, leaving None must NOT clobber it.
            window->ExtendsContentIntoTitleBar = true;
            window->WindowStyle = xaml::WindowStyle::None;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->WindowStyle = xaml::WindowStyle::ThreeDBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_ARE_EQUAL(xaml::WindowStyle::ThreeDBorderWindow, window->WindowStyle);
            VERIFY_IS_TRUE(presenter->HasBorder);
            VERIFY_IS_TRUE(presenter->HasTitleBar);
            VERIFY_IS_TRUE(window->ExtendsContentIntoTitleBar);
            VERIFY_IS_TRUE(window->AppWindow->TitleBar->ExtendsContentIntoTitleBar);
            VERIFY_ARE_EQUAL(0, static_cast<int>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW));
        });
    }

    void WindowIntegrationTests::TopLevelWindowTopmostAndPresenterSwap()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            VERIFY_IS_FALSE(window->Topmost);
            VERIFY_IS_FALSE(presenter->IsAlwaysOnTop);
            VERIFY_ARE_EQUAL(0, static_cast<int>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST));

            window->Topmost = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            VERIFY_IS_TRUE(window->Topmost);
            VERIFY_IS_TRUE(presenter->IsAlwaysOnTop);
            VERIFY_IS_TRUE((::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);

            // Switch to FullScreen and back to Overlapped: Topmost must be re-applied on presenter return.
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(window->Topmost);
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            VERIFY_IS_TRUE(window->Topmost);
            VERIFY_IS_TRUE(presenter->IsAlwaysOnTop);
            VERIFY_IS_TRUE((::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);

            window->Topmost = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(window.get());
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);

            VERIFY_IS_FALSE(window->Topmost);
            VERIFY_IS_FALSE(presenter->IsAlwaysOnTop);
            VERIFY_ARE_EQUAL(0, static_cast<int>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST));
        });
    }

    void WindowIntegrationTests::TopLevelWindowShowInTaskbarSync()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            VERIFY_IS_TRUE(window->ShowInTaskbar);
            VERIFY_IS_TRUE(window->AppWindow->IsShownInSwitchers);

            window->ShowInTaskbar = false;
            VERIFY_IS_FALSE(window->ShowInTaskbar);
            VERIFY_IS_FALSE(window->AppWindow->IsShownInSwitchers);

            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(window->ShowInTaskbar);
            VERIFY_IS_FALSE(window->AppWindow->IsShownInSwitchers);

            // Toggling ToolWindow -> SingleBorderWindow must preserve ShowInTaskbar = false.
            window->WindowStyle = xaml::WindowStyle::ToolWindow;
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(window->ShowInTaskbar);
            VERIFY_IS_FALSE(window->AppWindow->IsShownInSwitchers);

            window->ShowInTaskbar = true;
            VERIFY_IS_TRUE(window->ShowInTaskbar);
            VERIFY_IS_TRUE(window->AppWindow->IsShownInSwitchers);
        });
    }

    void WindowIntegrationTests::TopLevelWindowShowActivatedPreservesForeground()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser ownerWindow;
        WindowAutoCloser flyoutWindow;
        HWND ownerHwnd = nullptr;
        HWND flyoutHwnd = nullptr;

        RunOnUIThread([&]()
        {
            ownerWindow.Attach(ref new xaml::Window());
            ownerWindow->Title = L"Owner Window";
            ownerWindow->Activate();
            ownerHwnd = GetWindowHwnd(ownerWindow.get());
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ownerHwnd, ::GetForegroundWindow());

            flyoutWindow.Attach(ref new xaml::Window());
            flyoutWindow->Title = L"Non-Activating Flyout";
            flyoutWindow->ShowActivated = false;
            flyoutHwnd = GetWindowHwnd(flyoutWindow.get());

            flyoutWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // First Activate() with ShowActivated = false shows the window without stealing foreground.
            VERIFY_IS_TRUE(flyoutWindow->Visible);
            VERIFY_IS_TRUE(::IsWindowVisible(flyoutHwnd) != FALSE);
            VERIFY_ARE_EQUAL(ownerHwnd, ::GetForegroundWindow());

            // Calling Activate() again while already visible activates the window normally.
            flyoutWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(flyoutHwnd, ::GetForegroundWindow());
        });
    }

    void WindowIntegrationTests::TopLevelWindowPropertiesInMarkup()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser literalWindow;
        WindowAutoCloser resourceWindow;

        // 1. Literal markup attributes on <Window>
        RunOnUIThread([&]()
        {
            literalWindow.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L" ShowInTaskbar='False' Topmost='True' ShowActivated='False' WindowStyle='ToolWindow'>"
                L"  <Grid/>"
                L"</Window>")));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND hwnd = GetWindowHwnd(literalWindow.get());
            VERIFY_IS_FALSE(literalWindow->ShowInTaskbar);
            VERIFY_IS_FALSE(literalWindow->AppWindow->IsShownInSwitchers);
            VERIFY_IS_TRUE(literalWindow->Topmost);
            VERIFY_IS_FALSE(literalWindow->ShowActivated);
            VERIFY_ARE_EQUAL(xaml::WindowStyle::ToolWindow, literalWindow->WindowStyle);
            VERIFY_IS_TRUE((::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0);
            VERIFY_IS_TRUE((::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
        });

        // 2. Boxed StaticResource / ThemeResource values (<x:Boolean> and <WindowStyle>)
        RunOnUIThread([&]()
        {
            auto resources = xaml::Application::Current->Resources;
            resources->Insert(L"TestTopLevel_FalseBool", false);
            resources->Insert(L"TestTopLevel_TrueBool", true);
            resources->Insert(L"TestTopLevel_ToolWindowStyle", xaml::WindowStyle::ToolWindow);
            resources->Insert(L"TestTopLevel_WrongString", ref new Platform::String(L"NotABool"));
            resources->Insert(L"TestTopLevel_WrongEnum", xaml::Visibility::Collapsed);

            resourceWindow.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L" ShowInTaskbar='{StaticResource TestTopLevel_FalseBool}'"
                L" Topmost='{ThemeResource TestTopLevel_TrueBool}'"
                L" ShowActivated='{StaticResource TestTopLevel_FalseBool}'"
                L" WindowStyle='{StaticResource TestTopLevel_ToolWindowStyle}'>"
                L"  <Grid/>"
                L"</Window>")));

            VERIFY_IS_FALSE(resourceWindow->ShowInTaskbar);
            VERIFY_IS_TRUE(resourceWindow->Topmost);
            VERIFY_IS_FALSE(resourceWindow->ShowActivated);
            VERIFY_ARE_EQUAL(xaml::WindowStyle::ToolWindow, resourceWindow->WindowStyle);

            // 3. Wrong-type resources must fail rather than silently coercing.
            VerifyThrows([&]()
            {
                xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" Topmost='{StaticResource TestTopLevel_WrongString}'/>");
            });
            VerifyThrows([&]()
            {
                xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" ShowInTaskbar='{StaticResource TestTopLevel_WrongString}'/>");
            });
            VerifyThrows([&]()
            {
                xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" WindowStyle='{StaticResource TestTopLevel_WrongString}'/>");
            });
            VerifyThrows([&]()
            {
                xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" WindowStyle='{StaticResource TestTopLevel_WrongEnum}'/>");
            });

            resources->Remove(L"TestTopLevel_FalseBool");
            resources->Remove(L"TestTopLevel_TrueBool");
            resources->Remove(L"TestTopLevel_ToolWindowStyle");
            resources->Remove(L"TestTopLevel_WrongString");
            resources->Remove(L"TestTopLevel_WrongEnum");
        });
    }

    void WindowIntegrationTests::TopLevelWindowClosedLifecycle()
    {
        TestCleanupWrapper cleanup;
        xaml::Window^ window = nullptr;
        bool readDuringClosed = false;

        RunOnUIThread([&]()
        {
            window = ref new xaml::Window();
            window->ShowInTaskbar = false;
            window->Topmost = true;
            window->ShowActivated = false;
            window->WindowStyle = xaml::WindowStyle::ToolWindow;

            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    // Reading inside Closed before teardown must succeed.
                    VERIFY_IS_FALSE(window->ShowInTaskbar);
                    VERIFY_IS_TRUE(window->Topmost);
                    VERIFY_IS_FALSE(window->ShowActivated);
                    VERIFY_ARE_EQUAL(xaml::WindowStyle::ToolWindow, window->WindowStyle);
                    readDuringClosed = true;
                });

            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->Close();
            VERIFY_IS_TRUE(readDuringClosed);

            // After Close() completes, all getters and setters must fail with HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION).
            constexpr HRESULT kClosedError = HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);
            VerifyThrowsHResult(kClosedError, [&]() { (void)window->ShowInTaskbar; });
            VerifyThrowsHResult(kClosedError, [&]() { window->ShowInTaskbar = true; });
            VerifyThrowsHResult(kClosedError, [&]() { (void)window->Topmost; });
            VerifyThrowsHResult(kClosedError, [&]() { window->Topmost = false; });
            VerifyThrowsHResult(kClosedError, [&]() { (void)window->ShowActivated; });
            VerifyThrowsHResult(kClosedError, [&]() { window->ShowActivated = true; });
            VerifyThrowsHResult(kClosedError, [&]() { (void)window->WindowStyle; });
            VerifyThrowsHResult(kClosedError, [&]() { window->WindowStyle = xaml::WindowStyle::SingleBorderWindow; });
        });
    }

} } } } } }
#endif // MUX_PRERELEASE
