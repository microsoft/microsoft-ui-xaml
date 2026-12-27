// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DesktopWindowImplCoverageIntegrationTests.h"

#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>
#include <XamlTailored.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <ControlHelper.h>
#include <microsoft.ui.xaml.window.h> // for IWindowNative
#include <wrl.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    using Microsoft::UI::Windowing::AppWindowPresenterKind;
    using Microsoft::UI::Windowing::OverlappedPresenter;
    using Microsoft::UI::Windowing::OverlappedPresenterState;

    HWND HwndOfDesktopWindow(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&windowNative)));
        HWND hwnd = nullptr;
        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&hwnd));
        return hwnd;
    }

    // Polls until the predicate holds or the timeout elapses; never sleeps past the deadline.
    template <typename TPredicate>
    bool PollUntil(TPredicate&& predicate, ULONGLONG timeoutMs)
    {
        const ULONGLONG deadline = ::GetTickCount64() + timeoutMs;
        for (;;)
        {
            if (predicate())
            {
                return true;
            }
            const ULONGLONG now = ::GetTickCount64();
            if (now >= deadline)
            {
                return false;
            }
            const ULONGLONG remaining = deadline - now;
            ::Sleep(static_cast<DWORD>(remaining < 50 ? remaining : 50));
        }
    }

    int ValueOrMinusOne(Platform::IBox<int>^ value)
    {
        return value ? value->Value : -1;
    }

    RECT GetOuterRect(HWND hwnd)
    {
        RECT rect{};
        VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &rect));
        return rect;
    }

    // Outer width/height minus client width/height (the restored frame) in pixels.
    SIZE GetFrameSize(HWND hwnd)
    {
        const RECT outer = GetOuterRect(hwnd);
        RECT client{};
        VERIFY_IS_TRUE(!!::GetClientRect(hwnd, &client));
        return SIZE{ (outer.right - outer.left) - client.right, (outer.bottom - outer.top) - client.bottom };
    }

    double GetScale(HWND hwnd)
    {
        return static_cast<double>(::GetDpiForWindow(hwnd)) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
    }

    void VerifyRectsEqual(const RECT& expected, const RECT& actual, const wchar_t* label)
    {
        LOG_OUTPUT(L"%s: expected {%d,%d,%d,%d}, actual {%d,%d,%d,%d}", label,
            expected.left, expected.top, expected.right, expected.bottom, actual.left, actual.top, actual.right, actual.bottom);
        VERIFY_ARE_EQUAL(expected.left, actual.left);
        VERIFY_ARE_EQUAL(expected.top, actual.top);
        VERIFY_ARE_EQUAL(expected.right, actual.right);
        VERIFY_ARE_EQUAL(expected.bottom, actual.bottom);
    }

    void MoveAndResizeDesktopWindow(xaml::Window^ window, int x, int y, int width, int height)
    {
        ::Windows::Graphics::RectInt32 rect;
        rect.X = x;
        rect.Y = y;
        rect.Width = width;
        rect.Height = height;
        window->AppWindow->MoveAndResize(rect);
    }

    // Input tests need the target Window to own the foreground; callers VERIFY the result (hard precondition).
    bool EnsureForeground(HWND hwnd)
    {
        if (::GetForegroundWindow() != hwnd)
        {
            // A local ::SetForegroundWindow is refused under the foreground lock; the test infra server can obtain foreground
            // rights and retries.
            try
            {
                test_infra::IslandHelper::SetForegroundWindow(reinterpret_cast<UINT64>(hwnd));
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"IslandHelper::SetForegroundWindow failed: 0x%08x", e->HResult);
            }
        }
        return PollUntil([hwnd]() { return ::GetForegroundWindow() == hwnd; }, 2000);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    bool DesktopWindowImplCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DesktopWindowImplCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DesktopWindowImplCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyDpiChangedMessageMovesWindowToSuggestedRectAndKeepsSizeConstraints()
    {
        TestCleanupWrapper cleanup;
        struct State
        {
            std::atomic<int> sizeChangedCount{ 0 };
            wf::Size lastSize{};
            std::vector<float> widths; // UI thread only
        };
        auto state = std::make_shared<State>();
        WindowAutoCloser window;
        auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
        HWND hwnd = nullptr;
        OverlappedPresenter^ presenter = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            window->Activate();
            hwnd = HwndOfDesktopWindow(window.get());
            presenter = safe_cast<OverlappedPresenter^>(window->AppWindow->Presenter);
            sizeChangedRegistration.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                [state](Platform::Object^, xaml::WindowSizeChangedEventArgs^ args)
                {
                    state->lastSize = args->Size;
                    state->widths.push_back(args->Size.Width);
                    ++state->sizeChangedCount;
                }));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(hwnd != nullptr);
        VERIFY_IS_NOT_NULL(presenter);
        const UINT dpi = ::GetDpiForWindow(hwnd);
        const double scale = GetScale(hwnd);

        // Each message keeps the current DPI, so only the suggested rectangle changes.
        auto sendDpiChanged = [&](const RECT& suggested, const wchar_t* label)
        {
            state->sizeChangedCount = 0;
            RECT suggestedCopy = suggested;
            const LRESULT result = ::SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&suggestedCopy));
            VERIFY_ARE_EQUAL(static_cast<LRESULT>(0), result);
            VerifyRectsEqual(suggested, GetOuterRect(hwnd), label);

            RECT client{};
            VERIFY_IS_TRUE(!!::GetClientRect(hwnd, &client));
            LOG_OUTPUT(L"SizeChanged x%d: %f x %f, client %d x %d px", state->sizeChangedCount.load(),
                state->lastSize.Width, state->lastSize.Height, client.right, client.bottom);
            VERIFY_ARE_EQUAL(1, state->sizeChangedCount.load(), L"SizeChanged is raised once per resize.");
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(state->lastSize.Width - client.right / scale), 1.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(state->lastSize.Height - client.bottom / scale), 1.0);
        };

        sendDpiChanged(RECT{ 123, 97, 123 + 611, 97 + 433 }, L"Without constraints");

        int before[4]{};
        RunOnUIThread([&]()
        {
            window->MinWidth = 220.0;
            window->MinHeight = 160.0;
            window->MaxWidth = 900.0;
            window->MaxHeight = 700.0;
            before[0] = ValueOrMinusOne(presenter->PreferredMinimumWidth);
            before[1] = ValueOrMinusOne(presenter->PreferredMinimumHeight);
            before[2] = ValueOrMinusOne(presenter->PreferredMaximumWidth);
            before[3] = ValueOrMinusOne(presenter->PreferredMaximumHeight);
        });
        TestServices::WindowHelper->WaitForIdle();
        // The presenter holds each DIP constraint as client pixels plus the restored frame (outer window pixels).
        const SIZE frame = GetFrameSize(hwnd);
        const int expected[4] = {
            static_cast<int>(std::lround(220.0 * scale)) + frame.cx,
            static_cast<int>(std::lround(160.0 * scale)) + frame.cy,
            static_cast<int>(std::lround(900.0 * scale)) + frame.cx,
            static_cast<int>(std::lround(700.0 * scale)) + frame.cy };
        LOG_OUTPUT(L"Presenter constraints before: min %d x %d, max %d x %d (frame %d x %d)", before[0], before[1], before[2], before[3], frame.cx, frame.cy);
        for (int i = 0; i < 4; ++i)
        {
            VERIFY_ARE_EQUAL(expected[i], before[i]);
        }

        // Inside the constraints: OnDpiChanged clears them around the resize and must re-apply them afterwards.
        sendDpiChanged(RECT{ 150, 110, 150 + 587, 110 + 401 }, L"With constraints");

        int after[4]{};
        double minWidth = 0;
        double maxHeight = 0;
        RunOnUIThread([&]()
        {
            after[0] = ValueOrMinusOne(presenter->PreferredMinimumWidth);
            after[1] = ValueOrMinusOne(presenter->PreferredMinimumHeight);
            after[2] = ValueOrMinusOne(presenter->PreferredMaximumWidth);
            after[3] = ValueOrMinusOne(presenter->PreferredMaximumHeight);
            minWidth = window->MinWidth;
            maxHeight = window->MaxHeight;
        });
        LOG_OUTPUT(L"Presenter constraints after: min %d x %d, max %d x %d", after[0], after[1], after[2], after[3]);
        for (int i = 0; i < 4; ++i)
        {
            VERIFY_ARE_EQUAL(before[i], after[i], L"The presenter keeps the app's constraint after WM_DPICHANGED.");
        }
        VERIFY_ARE_EQUAL(220.0, minWidth);
        VERIFY_ARE_EQUAL(700.0, maxHeight);

        // Below MinWidth: OnDpiChanged clears the presenter constraints before SetWindowPos, so the suggested width is
        // applied even though it is narrower than MinWidth (a stale minimum track size would clamp it), and then puts
        // the app's constraints back on the presenter.
        const int minTrackWidth = ::GetSystemMetricsForDpi(SM_CXMINTRACK, dpi);
        const int narrowWidth = before[0] - 60;
        LOG_OUTPUT(L"Narrow suggested width %d px (presenter minimum %d px, system minimum track width %d px)", narrowWidth, before[0], minTrackWidth);
        // MinWidth=220 DIP is well above the system minimum track width (~136 px at 96 DPI, scaling with DPI), so this step always runs.
        VERIFY_IS_GREATER_THAN(narrowWidth, minTrackWidth, L"Precondition: the suggested width below MinWidth must still exceed the system minimum track width.");
        RunOnUIThread([&]() { state->widths.clear(); });
        const RECT narrow{ 150, 110, 150 + narrowWidth, 110 + 401 };
        RECT narrowCopy = narrow;
        VERIFY_ARE_EQUAL(static_cast<LRESULT>(0), ::SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&narrowCopy)));
        const RECT narrowRectAfterMessage = GetOuterRect(hwnd);
        TestServices::WindowHelper->WaitForIdle();
        const RECT narrowRectAfterIdle = GetOuterRect(hwnd);
        std::vector<float> narrowWidths;
        int afterNarrow[4]{};
        RunOnUIThread([&]()
        {
            narrowWidths = state->widths;
            afterNarrow[0] = ValueOrMinusOne(presenter->PreferredMinimumWidth);
            afterNarrow[1] = ValueOrMinusOne(presenter->PreferredMinimumHeight);
            afterNarrow[2] = ValueOrMinusOne(presenter->PreferredMaximumWidth);
            afterNarrow[3] = ValueOrMinusOne(presenter->PreferredMaximumHeight);
        });
        float narrowestWidth = (std::numeric_limits<float>::max)();
        for (const float width : narrowWidths)
        {
            LOG_OUTPUT(L"SizeChanged width %f", width);
            narrowestWidth = (std::min)(narrowestWidth, width);
        }
        const double expectedNarrowWidth = (narrowWidth - frame.cx) / scale;
        LOG_OUTPUT(L"Narrow: rect after message {%d,%d,%d,%d}, after idle {%d,%d,%d,%d}; narrowest SizeChanged %f, expected %f DIP; presenter min %d x %d, max %d x %d",
            narrowRectAfterMessage.left, narrowRectAfterMessage.top, narrowRectAfterMessage.right, narrowRectAfterMessage.bottom,
            narrowRectAfterIdle.left, narrowRectAfterIdle.top, narrowRectAfterIdle.right, narrowRectAfterIdle.bottom,
            narrowestWidth, expectedNarrowWidth, afterNarrow[0], afterNarrow[1], afterNarrow[2], afterNarrow[3]);
        VERIFY_IS_FALSE(narrowWidths.empty(), L"The narrower suggested rect resizes the Window.");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(narrowestWidth - expectedNarrowWidth), 1.0, L"The Window reaches the suggested width below MinWidth.");
        VERIFY_IS_LESS_THAN(narrowestWidth, 219.0f);
        for (int i = 0; i < 4; ++i)
        {
            VERIFY_ARE_EQUAL(before[i], afterNarrow[i], L"The presenter gets the app's constraint back after the resize.");
        }
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyActivateRestoresMinimizedWindowAndCoreWindowStaysNull()
    {
        TestCleanupWrapper cleanup;
        struct State
        {
            std::vector<bool> visibility; // UI thread only
        };
        auto state = std::make_shared<State>();
        WindowAutoCloser window;
        auto visibilityRegistration = CreateSafeEventRegistration(xaml::Window, VisibilityChanged);
        HWND hwnd = nullptr;
        OverlappedPresenter^ presenter = nullptr;
        bool coreWindowBeforeActivateIsNull = false;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            coreWindowBeforeActivateIsNull = window->CoreWindow == nullptr;
            MoveAndResizeDesktopWindow(window.get(), 90, 70, 520, 380);
            window->Activate();
            hwnd = HwndOfDesktopWindow(window.get());
            presenter = safe_cast<OverlappedPresenter^>(window->AppWindow->Presenter);
            visibilityRegistration.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowVisibilityChangedEventArgs^>(
                [state](Platform::Object^, xaml::WindowVisibilityChangedEventArgs^ args)
                {
                    state->visibility.push_back(args->Visible);
                }));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(hwnd != nullptr);
        VERIFY_IS_NOT_NULL(presenter);
        VERIFY_IS_TRUE(coreWindowBeforeActivateIsNull);
        const RECT restoredRect = GetOuterRect(hwnd);

        struct Snapshot
        {
            OverlappedPresenterState presenterState;
            bool visible;
            bool coreWindowIsNull;
            std::vector<bool> visibility;
        };
        auto snapshot = [&]()
        {
            Snapshot result{};
            RunOnUIThread([&]()
            {
                result.presenterState = presenter->State;
                result.visible = window->Visible;
                result.coreWindowIsNull = window->CoreWindow == nullptr;
                result.visibility = state->visibility;
            });
            return result;
        };
        auto waitForIconic = [&](bool iconic)
        {
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(PollUntil([hwnd, iconic]() { return !!::IsIconic(hwnd) == iconic; }, 5000));
            TestServices::WindowHelper->WaitForIdle();
        };

        RunOnUIThread([&]() { presenter->Minimize(); });
        waitForIconic(true);
        const auto minimized = snapshot();
        VERIFY_IS_TRUE(minimized.presenterState == OverlappedPresenterState::Minimized);
        VERIFY_IS_FALSE(minimized.visible);
        VERIFY_IS_TRUE(minimized.coreWindowIsNull);
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned>(minimized.visibility.size()));
        VERIFY_IS_FALSE(minimized.visibility[0]);

        // Activate on a minimized restored Window restores it (SW_SHOW would leave it minimized).
        RunOnUIThread([&]() { window->Activate(); });
        waitForIconic(false);
        const auto restored = snapshot();
        VERIFY_IS_TRUE(restored.presenterState == OverlappedPresenterState::Restored);
        VERIFY_IS_FALSE(!!::IsZoomed(hwnd));
        VERIFY_IS_TRUE(restored.visible);
        VERIFY_IS_TRUE(restored.coreWindowIsNull);
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned>(restored.visibility.size()));
        VERIFY_IS_TRUE(restored.visibility[1]);
        VerifyRectsEqual(restoredRect, GetOuterRect(hwnd), L"Restored bounds");

        // Minimized from maximized: Activate returns to maximized (SW_SHOWNORMAL would restore it).
        RunOnUIThread([&]() { presenter->Maximize(); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(PollUntil([hwnd]() { return !!::IsZoomed(hwnd); }, 5000));
        RunOnUIThread([&]() { presenter->Minimize(); });
        waitForIconic(true);
        RunOnUIThread([&]() { window->Activate(); });
        waitForIconic(false);
        const auto maximized = snapshot();
        VERIFY_IS_TRUE(maximized.presenterState == OverlappedPresenterState::Maximized);
        VERIFY_IS_TRUE(!!::IsZoomed(hwnd));
        VERIFY_IS_TRUE(maximized.visible);
        VERIFY_IS_TRUE(maximized.coreWindowIsNull);
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned>(maximized.visibility.size()));
        VERIFY_IS_FALSE(maximized.visibility[2]);
        VERIFY_IS_TRUE(maximized.visibility[3]);

        bool threwAfterClose = false;
        HRESULT hrAfterClose = S_OK;
        RunOnUIThread([&]()
        {
            window->Close();
            try
            {
                static_cast<void>(window->CoreWindow);
            }
            catch (Platform::Exception^ ex)
            {
                hrAfterClose = ex->HResult;
                threwAfterClose = true;
            }
        });
        LOG_OUTPUT(L"CoreWindow after Close: threw=%d hr=0x%08x", threwAfterClose, hrAfterClose);
        VERIFY_IS_TRUE(threwAfterClose, L"Window.CoreWindow throws once the Window is closed.");
        // DesktopWindowImpl::CheckIsWindowClosed originates E_INVALID_OPERATION.
        VERIFY_ARE_EQUAL(HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION), hrAfterClose);
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyMouseClickOnInactiveWindowRaisesPointerActivated()
    {
        TestCleanupWrapper cleanup;
        struct State
        {
            std::vector<xaml::WindowActivationState> first; // UI thread only
            std::vector<xaml::WindowActivationState> second;
        };
        auto state = std::make_shared<State>();
        WindowAutoCloser firstWindow;
        WindowAutoCloser secondWindow;
        auto firstActivated = CreateSafeEventRegistration(xaml::Window, Activated);
        auto secondActivated = CreateSafeEventRegistration(xaml::Window, Activated);
        HWND firstHwnd = nullptr;
        HWND secondHwnd = nullptr;

        RunOnUIThread([&]()
        {
            firstWindow.Attach(ref new xaml::Window());
            secondWindow.Attach(ref new xaml::Window());
            for (auto target : { firstWindow.get(), secondWindow.get() })
            {
                auto grid = ref new xaml_controls::Grid();
                grid->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightGray);
                target->Content = grid;
            }
            MoveAndResizeDesktopWindow(firstWindow.get(), 40, 60, 360, 300);
            MoveAndResizeDesktopWindow(secondWindow.get(), 460, 60, 360, 300);
            firstActivated.Attach(firstWindow.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowActivatedEventArgs^>(
                [state](Platform::Object^, xaml::WindowActivatedEventArgs^ args) { state->first.push_back(args->WindowActivationState); }));
            secondActivated.Attach(secondWindow.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowActivatedEventArgs^>(
                [state](Platform::Object^, xaml::WindowActivatedEventArgs^ args) { state->second.push_back(args->WindowActivationState); }));
            firstWindow->Activate();
            secondWindow->Activate();
            firstHwnd = HwndOfDesktopWindow(firstWindow.get());
            secondHwnd = HwndOfDesktopWindow(secondWindow.get());
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(firstHwnd != nullptr && secondHwnd != nullptr);
        VERIFY_IS_TRUE(EnsureForeground(secondHwnd), L"Precondition: the test Window must become the foreground window for injected input; the scenario cannot run otherwise.");

        std::vector<xaml::WindowActivationState> firstBefore;
        std::vector<xaml::WindowActivationState> secondBefore;
        RunOnUIThread([&]()
        {
            firstBefore = state->first;
            secondBefore = state->second;
            state->first.clear();
            state->second.clear();
        });
        LOG_OUTPUT(L"Activated events before the click: first %u, second %u",
            static_cast<unsigned>(firstBefore.size()), static_cast<unsigned>(secondBefore.size()));
        VERIFY_IS_FALSE(firstBefore.empty());
        VERIFY_IS_TRUE(firstBefore.front() == xaml::WindowActivationState::CodeActivated);
        VERIFY_IS_TRUE(firstBefore.back() == xaml::WindowActivationState::Deactivated);
        VERIFY_IS_FALSE(secondBefore.empty());
        VERIFY_IS_TRUE(secondBefore.back() == xaml::WindowActivationState::CodeActivated);

        // Click the caption (system-drawn non-client area) of the inactive Window.
        const RECT firstRect = GetOuterRect(firstHwnd);
        POINT clientOrigin{};
        VERIFY_IS_TRUE(!!::ClientToScreen(firstHwnd, &clientOrigin));
        const POINT clickPoint{ firstRect.left + 97, (firstRect.top + clientOrigin.y) / 2 + 4 };
        const LRESULT hitTest = ::SendMessageW(firstHwnd, WM_NCHITTEST, 0, MAKELPARAM(clickPoint.x, clickPoint.y));
        LOG_OUTPUT(L"Click at (%d,%d), client origin y %d, hit test %d", clickPoint.x, clickPoint.y, clientOrigin.y, static_cast<int>(hitTest));
        VERIFY_ARE_EQUAL(static_cast<LRESULT>(HTCAPTION), hitTest, L"The click point is on the caption.");
        VERIFY_IS_TRUE(::GetAncestor(::WindowFromPoint(clickPoint), GA_ROOT) == firstHwnd, L"The click point is over the inactive Window.");

        VERIFY_IS_TRUE(!!::SetCursorPos(clickPoint.x, clickPoint.y));
        INPUT clicks[2]{};
        clicks[0].type = INPUT_MOUSE;
        clicks[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        clicks[1].type = INPUT_MOUSE;
        clicks[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        VERIFY_ARE_EQUAL(2u, ::SendInput(2, clicks, sizeof(INPUT)));
        VERIFY_IS_TRUE(PollUntil([firstHwnd]() { return ::GetForegroundWindow() == firstHwnd; }, 5000));
        TestServices::WindowHelper->WaitForIdle();

        std::vector<xaml::WindowActivationState> firstAfter;
        std::vector<xaml::WindowActivationState> secondAfter;
        RunOnUIThread([&]()
        {
            firstAfter = state->first;
            secondAfter = state->second;
        });
        LOG_OUTPUT(L"Activated events after the click: first %u (last %d), second %u",
            static_cast<unsigned>(firstAfter.size()), firstAfter.empty() ? -1 : static_cast<int>(firstAfter.back()), static_cast<unsigned>(secondAfter.size()));
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned>(firstAfter.size()));
        VERIFY_IS_TRUE(firstAfter[0] == xaml::WindowActivationState::PointerActivated);
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned>(secondAfter.size()));
        VERIFY_IS_TRUE(secondAfter[0] == xaml::WindowActivationState::Deactivated);
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyCloseDuringDeferredResizeOnPresenterReturnKeepsPresenterConstraints()
    {
        TestCleanupWrapper cleanup;
        struct State
        {
            OverlappedPresenter^ presenter = nullptr;
            bool closedInHandler = false;
            int minimumAfterClose = -2;
            std::atomic<int> closedCount{ 0 };
        };
        auto state = std::make_shared<State>();
        WindowAutoCloser window;
        auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
        auto closedRegistration = CreateSafeEventRegistration(xaml::Window, Closed);
        int initialMinimum = -2;
        bool isFullScreen = false;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            window->Width = 400.0;
            window->Height = 300.0;
            window->MinWidth = 150.0;
            window->Activate();
            state->presenter = safe_cast<OverlappedPresenter^>(window->AppWindow->Presenter);
            closedRegistration.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^) { ++state->closedCount; }));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(state->presenter);

        RunOnUIThread([&]()
        {
            initialMinimum = ValueOrMinusOne(state->presenter->PreferredMinimumWidth);
            window->AppWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        int minimumAfterSetPresenter = -2;
        RunOnUIThread([&]()
        {
            isFullScreen = window->AppWindow->Presenter->Kind == AppWindowPresenterKind::FullScreen;
            // Both are only stored while FullScreen is active and are applied when the overlapped presenter returns.
            window->MinWidth = 180.0;
            window->Width = 420.0;
            sizeChangedRegistration.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                [state](Platform::Object^ sender, xaml::WindowSizeChangedEventArgs^ args)
                {
                    if (!state->closedInHandler && std::abs(args->Size.Width - 420.0f) <= 1.0f)
                    {
                        state->closedInHandler = true;
                        safe_cast<xaml::Window^>(sender)->Close();
                        state->minimumAfterClose = ValueOrMinusOne(state->presenter->PreferredMinimumWidth);
                    }
                }));
            window->AppWindow->SetPresenter(state->presenter);
            minimumAfterSetPresenter = ValueOrMinusOne(state->presenter->PreferredMinimumWidth);
        });
        TestServices::WindowHelper->WaitForIdle();

        int finalMinimum = -2;
        double minWidth = 0;
        double width = 0;
        RunOnUIThread([&]()
        {
            finalMinimum = ValueOrMinusOne(state->presenter->PreferredMinimumWidth);
            minWidth = window->MinWidth;
            width = window->Width;
        });
        LOG_OUTPUT(L"PreferredMinimumWidth: initial %d, after close %d, after SetPresenter %d, final %d",
            initialMinimum, state->minimumAfterClose, minimumAfterSetPresenter, finalMinimum);
        VERIFY_IS_TRUE(isFullScreen);
        VERIFY_IS_TRUE(state->closedInHandler, L"The deferred Width resize raises SizeChanged with the new width.");
        VERIFY_ARE_EQUAL(1, state->closedCount.load());
        VERIFY_IS_GREATER_THAN(initialMinimum, 0);
        VERIFY_ARE_EQUAL(initialMinimum, state->minimumAfterClose);
        VERIFY_ARE_EQUAL(initialMinimum, minimumAfterSetPresenter, L"The closed Window does not apply MinWidth=180 to the presenter.");
        VERIFY_ARE_EQUAL(initialMinimum, finalMinimum);
        VERIFY_ARE_EQUAL(180.0, minWidth);
        VERIFY_ARE_EQUAL(420.0, width);
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyHugeFiniteMaxSizeSaturatesPresenterMaximum()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        OverlappedPresenter^ presenter = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            window->Width = 400.0;
            window->Height = 300.0;
            window->Activate();
            hwnd = HwndOfDesktopWindow(window.get());
            presenter = safe_cast<OverlappedPresenter^>(window->AppWindow->Presenter);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(hwnd != nullptr);
        VERIFY_IS_NOT_NULL(presenter);
        const RECT before = GetOuterRect(hwnd);
        const SIZE frame = GetFrameSize(hwnd);
        const double scale = GetScale(hwnd);

        HRESULT setHr = S_OK;
        double maxWidth = 0;
        double maxHeight = 0;
        int presenterMaxWidth = -2;
        int presenterMaxHeight = -2;
        RunOnUIThread([&]()
        {
            try
            {
                window->MaxWidth = 3.0e9;
                window->MaxHeight = 5.0e9;
            }
            catch (Platform::Exception^ ex)
            {
                setHr = ex->HResult;
            }
            maxWidth = window->MaxWidth;
            maxHeight = window->MaxHeight;
            presenterMaxWidth = ValueOrMinusOne(presenter->PreferredMaximumWidth);
            presenterMaxHeight = ValueOrMinusOne(presenter->PreferredMaximumHeight);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(S_OK, setHr);
        VERIFY_ARE_EQUAL(3.0e9, maxWidth);
        VERIFY_ARE_EQUAL(5.0e9, maxHeight);
        VERIFY_ARE_EQUAL((std::numeric_limits<int>::max)(), presenterMaxWidth);
        VERIFY_ARE_EQUAL((std::numeric_limits<int>::max)(), presenterMaxHeight);
        VerifyRectsEqual(before, GetOuterRect(hwnd), L"Window after huge maximums");

        // Positive control: an in-range maximum maps to client pixels plus the frame.
        int controlMaxWidth = -2;
        RunOnUIThread([&]()
        {
            window->MaxWidth = 800.0;
            controlMaxWidth = ValueOrMinusOne(presenter->PreferredMaximumWidth);
        });
        LOG_OUTPUT(L"MaxWidth 800 -> presenter %d (scale %f, frame %d)", controlMaxWidth, scale, frame.cx);
        VERIFY_ARE_EQUAL(static_cast<int>(std::lround(800.0 * scale)) + frame.cx, controlMaxWidth);
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyPresenterAndDpiChangesDuringCloseAreIgnored()
    {
        TestCleanupWrapper cleanup;
        struct State
        {
            Microsoft::UI::Windowing::AppWindow^ appWindow = nullptr;
            OverlappedPresenter^ presenter = nullptr;
            HWND hwnd = nullptr;
            UINT dpi = 0;
            int hiddenCount = 0;
            bool presenterIsOverlappedInHandler = false;
            LONG clientWidthAfterPresenter = -1;
            LRESULT dpiResult = -1;
            RECT rectAfterDpi{};
            int minimumAfterDpi = -2;
            std::atomic<int> closedCount{ 0 };
        };
        const RECT suggested{ 150, 110, 150 + 587, 110 + 401 };
        auto state = std::make_shared<State>();
        WindowAutoCloser window;
        auto visibilityRegistration = CreateSafeEventRegistration(xaml::Window, VisibilityChanged);
        auto closedRegistration = CreateSafeEventRegistration(xaml::Window, Closed);

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            window->Width = 400.0;
            window->Height = 300.0;
            window->MinWidth = 200.0;
            window->Activate();
            state->appWindow = window->AppWindow;
            state->presenter = safe_cast<OverlappedPresenter^>(state->appWindow->Presenter);
            state->hwnd = HwndOfDesktopWindow(window.get());
            state->dpi = ::GetDpiForWindow(state->hwnd);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(state->hwnd != nullptr);
        VERIFY_IS_NOT_NULL(state->presenter);
        RECT client{};
        VERIFY_IS_TRUE(!!::GetClientRect(state->hwnd, &client));
        const LONG restoredClientWidth = client.right;

        int initialMinimum = -2;
        RunOnUIThread([&]()
        {
            initialMinimum = ValueOrMinusOne(state->presenter->PreferredMinimumWidth);
            state->appWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Pending until a sizing presenter returns.
            window->Width = 420.0;
            visibilityRegistration.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowVisibilityChangedEventArgs^>(
                [state, suggested](Platform::Object^, xaml::WindowVisibilityChangedEventArgs^ args)
                {
                    if (args->Visible || state->hiddenCount++ > 0)
                    {
                        return;
                    }
                    try
                    {
                        state->appWindow->SetPresenter(state->presenter);
                        state->presenterIsOverlappedInHandler = state->appWindow->Presenter->Kind == AppWindowPresenterKind::Overlapped;
                        RECT clientRect{};
                        if (::GetClientRect(state->hwnd, &clientRect))
                        {
                            state->clientWidthAfterPresenter = clientRect.right;
                        }
                        RECT suggestedCopy = suggested;
                        state->dpiResult = ::SendMessageW(state->hwnd, WM_DPICHANGED, MAKEWPARAM(state->dpi, state->dpi), reinterpret_cast<LPARAM>(&suggestedCopy));
                        ::GetWindowRect(state->hwnd, &state->rectAfterDpi);
                        state->minimumAfterDpi = ValueOrMinusOne(state->presenter->PreferredMinimumWidth);
                    }
                    catch (Platform::Exception^ ex)
                    {
                        LOG_OUTPUT(L"VisibilityChanged handler failed 0x%08x", ex->HResult);
                    }
                }));
            closedRegistration.Attach(window.get(), ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [state](Platform::Object^, xaml::WindowEventArgs^) { ++state->closedCount; }));
            window->Close();
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Restored client width %d, after SetPresenter %d; MinimumWidth initial %d, after WM_DPICHANGED %d",
            restoredClientWidth, state->clientWidthAfterPresenter, initialMinimum, state->minimumAfterDpi);
        VERIFY_ARE_EQUAL(1, state->closedCount.load());
        VERIFY_ARE_EQUAL(1, state->hiddenCount);
        VERIFY_IS_TRUE(state->presenterIsOverlappedInHandler);
        VERIFY_ARE_EQUAL(restoredClientWidth, state->clientWidthAfterPresenter, L"The closing Window does not apply its pending Width.");
        VERIFY_ARE_EQUAL(static_cast<LRESULT>(0), state->dpiResult);
        VerifyRectsEqual(suggested, state->rectAfterDpi, L"Closing Window after WM_DPICHANGED");
        VERIFY_IS_GREATER_THAN(initialMinimum, 0);
        VERIFY_ARE_EQUAL(initialMinimum, state->minimumAfterDpi, L"The closing Window does not clear its MinWidth constraint.");
    }

    void DesktopWindowImplCoverageIntegrationTests::VerifyTabWithoutFocusableElementKeepsFocusInWindow()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            auto panel = ref new xaml_controls::StackPanel();
            auto text = ref new xaml_controls::TextBlock();
            text->Text = L"1";
            panel->Children->Append(text);
            window->Content = panel;
            window->Activate();
            hwnd = HwndOfDesktopWindow(window.get());
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(hwnd != nullptr);
        VERIFY_IS_TRUE(EnsureForeground(hwnd), L"Precondition: the test Window must become the foreground window for injected input; the scenario cannot run otherwise.");

        struct FocusSnapshot
        {
            Platform::String^ xamlFocus;
            bool win32FocusInWindow;
            bool isForeground;
        };
        auto snapshot = [&](const wchar_t* label)
        {
            FocusSnapshot result{};
            RunOnUIThread([&]()
            {
                auto focused = xaml_input::FocusManager::GetFocusedElement(window->Content->XamlRoot);
                result.xamlFocus = focused ? focused->GetType()->FullName : nullptr;
                const HWND focus = ::GetFocus();
                result.win32FocusInWindow = focus != nullptr && (focus == hwnd || ::IsChild(hwnd, focus));
            });
            result.isForeground = ::GetForegroundWindow() == hwnd;
            LOG_OUTPUT(L"%s: XAML focus %s, Win32 focus in Window %d, foreground %d", label,
                result.xamlFocus ? result.xamlFocus->Data() : L"<none>", result.win32FocusInWindow, result.isForeground);
            return result;
        };
        const auto beforeKey = snapshot(L"Before Tab");
        VERIFY_IS_NULL(beforeKey.xamlFocus);
        VERIFY_IS_TRUE(beforeKey.win32FocusInWindow);

        // With nothing to focus, Tab departs from the content; the Window asks the content for its first (or last)
        // element, the content finds none and departs again with the same request id, which the Window must not
        // turn into another navigation. No public observable shows the departure itself; the positive control below
        // shows the same injected Tab reaches the content.
        for (const bool reverse : { false, true })
        {
            if (reverse)
            {
                TestServices::KeyboardHelper->ShiftTab();
            }
            else
            {
                TestServices::KeyboardHelper->Tab();
            }
            TestServices::WindowHelper->WaitForIdle();
            const auto afterKey = snapshot(reverse ? L"After Shift+Tab" : L"After Tab");
            VERIFY_IS_NULL(afterKey.xamlFocus);
            VERIFY_IS_TRUE(afterKey.win32FocusInWindow, L"Keyboard focus stays inside the Window.");
            VERIFY_IS_TRUE(afterKey.isForeground);
        }

        // Positive control: once the content has tab stops, Tab from the last one wraps to the first.
        xaml_controls::Button^ first = nullptr;
        xaml_controls::Button^ last = nullptr;
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            first = ref new xaml_controls::Button();
            first->Content = ref new Platform::String(L"1");
            last = ref new xaml_controls::Button();
            last->Content = ref new Platform::String(L"2");
            panel->Children->Append(first);
            panel->Children->Append(last);
            window->Content = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { last->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();
        bool wrappedToFirst = false;
        xaml::FocusState firstFocusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]()
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(first->XamlRoot);
            wrappedToFirst = ControlHelper::AreSameObject(focused, first);
            firstFocusState = first->FocusState;
        });
        VERIFY_IS_TRUE(wrappedToFirst);
        VERIFY_IS_TRUE(firstFocusState == xaml::FocusState::Keyboard);
    }
} } } } } }
