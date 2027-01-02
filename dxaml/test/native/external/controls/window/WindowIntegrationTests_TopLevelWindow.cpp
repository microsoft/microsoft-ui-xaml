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

        // 2. Boxed StaticResource / ThemeResource values (including XAML-declared <x:Boolean> resources)
        RunOnUIThread([&]()
        {
            auto xamlDict = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <x:Boolean x:Key='TestTopLevel_FalseBool'>False</x:Boolean>"
                L"  <x:Boolean x:Key='TestTopLevel_TrueBool'>True</x:Boolean>"
                L"</ResourceDictionary>"));

            auto resources = xaml::Application::Current->Resources;
            resources->MergedDictionaries->Append(xamlDict);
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

            unsigned int dictIndex = 0;
            if (resources->MergedDictionaries->IndexOf(xamlDict, &dictIndex))
            {
                resources->MergedDictionaries->RemoveAt(dictIndex);
            }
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

    void WindowIntegrationTests::TopLevelWindowToolWindowPresenterReplacement()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Case 1: Replace presenter while ToolWindow is active, let AppWindow.Changed settle, then leave ToolWindow.
        Microsoft::UI::Windowing::OverlappedPresenter^ originalPresenter = nullptr;
        Microsoft::UI::Windowing::OverlappedPresenter^ replacementPresenter = nullptr;
        RunOnUIThread([&]()
        {
            originalPresenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            originalPresenter->IsMinimizable = true;
            originalPresenter->IsMaximizable = true;

            window->WindowStyle = xaml::WindowStyle::ToolWindow;
            VERIFY_IS_FALSE(originalPresenter->IsMinimizable);
            VERIFY_IS_FALSE(originalPresenter->IsMaximizable);

            // Swap in a new OverlappedPresenter with distinct capabilities (Min=false, Max=true).
            replacementPresenter = Microsoft::UI::Windowing::OverlappedPresenter::Create();
            replacementPresenter->IsMinimizable = false;
            replacementPresenter->IsMaximizable = true;
            window->AppWindow->SetPresenter(replacementPresenter);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Original presenter's saved min/max settings must be restored when swapped out.
            VERIFY_IS_TRUE(originalPresenter->IsMinimizable);
            VERIFY_IS_TRUE(originalPresenter->IsMaximizable);

            // While still in ToolWindow, replacementPresenter has min/max disabled.
            VERIFY_IS_FALSE(replacementPresenter->IsMinimizable);
            VERIFY_IS_FALSE(replacementPresenter->IsMaximizable);

            // Leaving ToolWindow must restore replacementPresenter's own {false, true}, not originalPresenter's {true, true}.
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(replacementPresenter->IsMinimizable);
            VERIFY_IS_TRUE(replacementPresenter->IsMaximizable);
        });

        // Case 2: Swap in a dialog presenter and immediately leave ToolWindow synchronously; must restore old presenter without clobbering dialog presenter.
        Microsoft::UI::Windowing::OverlappedPresenter^ dialogPresenter = nullptr;
        RunOnUIThread([&]()
        {
            replacementPresenter->IsMinimizable = true;
            replacementPresenter->IsMaximizable = true;
            window->WindowStyle = xaml::WindowStyle::ToolWindow;

            dialogPresenter = Microsoft::UI::Windowing::OverlappedPresenter::CreateForDialog();
            VERIFY_IS_FALSE(dialogPresenter->IsMinimizable);
            VERIFY_IS_FALSE(dialogPresenter->IsMaximizable);
            window->AppWindow->SetPresenter(dialogPresenter);
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(replacementPresenter->IsMinimizable);
            VERIFY_IS_TRUE(replacementPresenter->IsMaximizable);
            VERIFY_IS_FALSE(dialogPresenter->IsMinimizable);
            VERIFY_IS_FALSE(dialogPresenter->IsMaximizable);
        });
    }

    void WindowIntegrationTests::TopLevelWindowToolWindowLeaveDuringNonOverlappedPresenter()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        Microsoft::UI::Windowing::OverlappedPresenter^ heldPresenter = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Case 1: ToolWindow -> FullScreen -> None -> return to heldPresenter.
        RunOnUIThread([&]()
        {
            heldPresenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            heldPresenter->IsMinimizable = true;
            heldPresenter->IsMaximizable = false;

            window->WindowStyle = xaml::WindowStyle::ToolWindow;
            VERIFY_IS_FALSE(heldPresenter->IsMinimizable);
            VERIFY_IS_FALSE(heldPresenter->IsMaximizable);

            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->WindowStyle = xaml::WindowStyle::None;
            window->AppWindow->SetPresenter(heldPresenter);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml::WindowStyle::None, window->WindowStyle);
            VERIFY_IS_FALSE(heldPresenter->HasBorder);
            VERIFY_IS_FALSE(heldPresenter->HasTitleBar);
            // Held presenter's saved min/max must be restored independently of the None border branch.
            VERIFY_IS_TRUE(heldPresenter->IsMinimizable);
            VERIFY_IS_FALSE(heldPresenter->IsMaximizable);

            // Case 2: ToolWindow -> FullScreen -> SingleBorderWindow -> return to heldPresenter.
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            heldPresenter->IsMinimizable = false;
            heldPresenter->IsMaximizable = true;
            window->WindowStyle = xaml::WindowStyle::ToolWindow;
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
            window->AppWindow->SetPresenter(heldPresenter);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);
            VERIFY_IS_TRUE(heldPresenter->HasBorder);
            VERIFY_IS_TRUE(heldPresenter->HasTitleBar);
            VERIFY_IS_FALSE(heldPresenter->IsMinimizable);
            VERIFY_IS_TRUE(heldPresenter->IsMaximizable);
        });
    }

    void WindowIntegrationTests::TopLevelWindowShowActivatedPreservesMaximizedState()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser ownerWindow;
        WindowAutoCloser maxWindow;
        HWND ownerHwnd = nullptr;
        HWND maxHwnd = nullptr;

        RunOnUIThread([&]()
        {
            ownerWindow.Attach(ref new xaml::Window());
            ownerWindow->Title = L"Owner For Maximized NoActivate";
            ownerWindow->Activate();
            ownerHwnd = GetWindowHwnd(ownerWindow.get());
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            maxWindow.Attach(ref new xaml::Window());
            maxWindow->Title = L"Maximized Non-Activating Window";
            maxWindow->ShowActivated = false;
            maxHwnd = GetWindowHwnd(maxWindow.get());

            // Simulate a hidden, maximized HWND (as produced by restoring a saved maximized placement with KeepHidden).
            ::ShowWindow(maxHwnd, SW_SHOWMAXIMIZED);
            ::ShowWindow(maxHwnd, SW_HIDE);
            VERIFY_IS_TRUE(::IsZoomed(maxHwnd) != FALSE);
            VERIFY_IS_FALSE(::IsWindowVisible(maxHwnd) != FALSE);

            ::SetForegroundWindow(ownerHwnd);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ownerHwnd, ::GetForegroundWindow());
            maxWindow->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(::IsWindowVisible(maxHwnd) != FALSE);
            VERIFY_IS_TRUE(::IsZoomed(maxHwnd) != FALSE);
            VERIFY_ARE_EQUAL(ownerHwnd, ::GetForegroundWindow());
        });
    }

    void WindowIntegrationTests::TopLevelWindowStyleNoneRefreshesSizeConstraints()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        int minWidthWithChrome = 0;
        int minHeightWithChrome = 0;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->MinWidth = 400.0;
            window->MinHeight = 300.0;
            window->MaxWidth = 650.0;
            window->MaxHeight = 520.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_NOT_NULL(presenter->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(presenter->PreferredMinimumHeight);
            minWidthWithChrome = presenter->PreferredMinimumWidth->Value;
            minHeightWithChrome = presenter->PreferredMinimumHeight->Value;

            window->WindowStyle = xaml::WindowStyle::None;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_NOT_NULL(presenter->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(presenter->PreferredMinimumHeight);
            // Borderless frame removes caption chrome, so outer minimum height must shrink.
            VERIFY_IS_LESS_THAN(presenter->PreferredMinimumHeight->Value, minHeightWithChrome);

            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_NOT_NULL(presenter->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(presenter->PreferredMinimumHeight);
            VERIFY_ARE_EQUAL(minWidthWithChrome, presenter->PreferredMinimumWidth->Value);
            VERIFY_ARE_EQUAL(minHeightWithChrome, presenter->PreferredMinimumHeight->Value);
        });
    }

    namespace
    {
        struct ReentrantSubclassState
        {
            xaml::Window^ window = nullptr;
            WNDPROC origWndProc = nullptr;
            bool triggered = false;
        };

        ReentrantSubclassState* g_reentrantSubclassState = nullptr;

        LRESULT CALLBACK ReentrantStyleSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            auto* state = g_reentrantSubclassState;
            WNDPROC origProc = state ? state->origWndProc : ::DefWindowProcW;
            LRESULT result = ::CallWindowProcW(origProc, hwnd, msg, wParam, lParam);

            if (state && !state->triggered && msg == WM_STYLECHANGED && wParam == GWL_EXSTYLE)
            {
                const auto* styleStruct = reinterpret_cast<const STYLESTRUCT*>(lParam);
                if (styleStruct && (styleStruct->styleNew & WS_EX_TOOLWINDOW) != 0)
                {
                    state->triggered = true;
                    state->window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
                }
            }

            return result;
        }
    }

    void WindowIntegrationTests::TopLevelWindowStyleReentrantSubclassChange()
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
            ReentrantSubclassState state{};
            state.window = window.get();
            state.origWndProc = reinterpret_cast<WNDPROC>(
                ::SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&ReentrantStyleSubclassProc)));
            g_reentrantSubclassState = &state;

            auto restoreProc = [&]()
            {
                ::SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(state.origWndProc));
                g_reentrantSubclassState = nullptr;
            };

            try
            {
                window->WindowStyle = xaml::WindowStyle::ToolWindow;
            }
            catch (...)
            {
                restoreProc();
                throw;
            }
            restoreProc();

            VERIFY_IS_TRUE(state.triggered);
            VERIFY_ARE_EQUAL(xaml::WindowStyle::SingleBorderWindow, window->WindowStyle);
            VERIFY_ARE_EQUAL(0, static_cast<int>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW));

            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_TRUE(presenter->IsMinimizable);
            VERIFY_IS_TRUE(presenter->IsMaximizable);
        });
    }

    void WindowIntegrationTests::TopLevelWindowShowActivatedVisibilityChangedCloseLifetime()
    {
        TestCleanupWrapper cleanup;
        bool visibilityChangedFired = false;

        RunOnUIThread([&]()
        {
            xaml::Window^ window = ref new xaml::Window();
            window->ShowActivated = false;

            window->VisibilityChanged += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowVisibilityChangedEventArgs^>(
                [&](Platform::Object^, xaml::WindowVisibilityChangedEventArgs^ args)
                {
                    if (args->Visible && window != nullptr)
                    {
                        visibilityChangedFired = true;
                        auto toClose = window;
                        window = nullptr;
                        toClose->Close();
                    }
                });

            // Activate must keep the Window alive through VisibilityChanged dispatch and cleanup even after
            // the handler closes the window and drops the caller's only owning reference.
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(visibilityChangedFired);
    }

    void WindowIntegrationTests::TopLevelWindowStyleAndClientSizeDuringNonOverlappedPresenter()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Enter FullScreen, set both WindowStyle.None and Width/Height, then return to Overlapped.
        RunOnUIThread([&]()
        {
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->WindowStyle = xaml::WindowStyle::None;
            window->Width = 520.0;
            window->Height = 360.0;
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_FALSE(presenter->HasBorder);
            VERIFY_IS_FALSE(presenter->HasTitleBar);
            const auto bounds = window->Bounds;
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(bounds.Width - 520.0f), 2.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(bounds.Height - 360.0f), 2.0f);

            // Reverse: enter FullScreen while in None, set SingleBorderWindow + new Width/Height, return to Overlapped.
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
            window->Width = 480.0;
            window->Height = 340.0;
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_TRUE(presenter->HasBorder);
            VERIFY_IS_TRUE(presenter->HasTitleBar);
            const auto bounds = window->Bounds;
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(bounds.Width - 480.0f), 2.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(bounds.Height - 340.0f), 2.0f);
        });
    }

    void WindowIntegrationTests::TopLevelWindowStyleNonePreservesCustomBorderAndPresenterSwap()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        Microsoft::UI::Windowing::OverlappedPresenter^ presenterA = nullptr;
        Microsoft::UI::Windowing::OverlappedPresenter^ presenterB = nullptr;
        Microsoft::UI::Windowing::OverlappedPresenter^ presenterC = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Case 1: Custom SetBorderAndTitleBar(true, false) is preserved across None -> SingleBorderWindow.
        RunOnUIThread([&]()
        {
            presenterA = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            presenterA->SetBorderAndTitleBar(true, false);
            VERIFY_IS_TRUE(presenterA->HasBorder);
            VERIFY_IS_FALSE(presenterA->HasTitleBar);

            window->WindowStyle = xaml::WindowStyle::None;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(presenterA->HasBorder);
            VERIFY_IS_FALSE(presenterA->HasTitleBar);

            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(presenterA->HasBorder);
            VERIFY_IS_FALSE(presenterA->HasTitleBar);

            // Case 2: Swapping presenterA -> presenterB while in None restores presenterA and saves presenterB's own settings.
            window->WindowStyle = xaml::WindowStyle::None;
            presenterB = Microsoft::UI::Windowing::OverlappedPresenter::Create();
            presenterB->SetBorderAndTitleBar(true, true);
            window->AppWindow->SetPresenter(presenterB);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(presenterA->HasBorder);
            VERIFY_IS_FALSE(presenterA->HasTitleBar);
            VERIFY_IS_FALSE(presenterB->HasBorder);
            VERIFY_IS_FALSE(presenterB->HasTitleBar);

            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(presenterB->HasBorder);
            VERIFY_IS_TRUE(presenterB->HasTitleBar);

            // Case 3: Deferred restore after FullScreen restores presenterA without clobbering a newly attached presenterC.
            window->AppWindow->SetPresenter(presenterA);
            window->WindowStyle = xaml::WindowStyle::None;
            window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window->WindowStyle = xaml::WindowStyle::SingleBorderWindow;
            presenterC = Microsoft::UI::Windowing::OverlappedPresenter::Create();
            presenterC->SetBorderAndTitleBar(true, false);
            window->AppWindow->SetPresenter(presenterC);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(presenterA->HasBorder);
            VERIFY_IS_FALSE(presenterA->HasTitleBar);
            VERIFY_IS_TRUE(presenterC->HasBorder);
            VERIFY_IS_FALSE(presenterC->HasTitleBar);
        });
    }

} } } } } }
#endif // MUX_PRERELEASE
