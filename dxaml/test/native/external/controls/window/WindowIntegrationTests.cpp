// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"

#include <cmath>
// Used to subclass the test HWND and inspect its native sizing request.
#include <commctrl.h>
#include <dwmapi.h>
#include <limits>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TransparentWindowTestHelpers.h>
#include <ControlHelper.h>
#include <WindowAutoCloser.h>
#include <Versioning.h>
#include <microsoft.ui.xaml.window.h> // for IWindowNative
#include <wrl.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    HWND GetWindowHandle(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&windowNative)));
        VERIFY_IS_NOT_NULL(windowNative.Get());

        HWND windowHandle = nullptr;
        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
        VERIFY_IS_TRUE(windowHandle != nullptr);
        return windowHandle;
    }

    HWND FindDesktopChildSiteBridge(HWND parentWindow)
    {
        HWND bridgeWindow = nullptr;
        ::EnumChildWindows(
            parentWindow,
            [](HWND childWindow, LPARAM result) -> BOOL
            {
                wchar_t className[128]{};
                if (::GetClassNameW(childWindow, className, ARRAYSIZE(className)) > 0 &&
                    wcscmp(className, L"Microsoft.UI.Content.DesktopChildSiteBridge") == 0)
                {
                    *reinterpret_cast<HWND*>(result) = childWindow;
                    return FALSE;
                }

                return TRUE;
            },
            reinterpret_cast<LPARAM>(&bridgeWindow));

        return bridgeWindow;
    }

    int GetDesktopChildSiteBridgeTopOffset(HWND parentWindow)
    {
        const HWND bridgeWindow = FindDesktopChildSiteBridge(parentWindow);
        VERIFY_IS_TRUE(bridgeWindow != nullptr, L"The Window should host XAML in a DesktopChildSiteBridge.");

        POINT clientOrigin{};
        VERIFY_IS_TRUE(!!::ClientToScreen(parentWindow, &clientOrigin));

        RECT bridgeRect{};
        VERIFY_IS_TRUE(!!::GetWindowRect(bridgeWindow, &bridgeRect));
        return bridgeRect.top - clientOrigin.y;
    }

    // Send WM_ERASEBKGND with an in-memory bitmap and return the colors painted at
    // (0, 0) and (0, 1): the top row and the background immediately below it.
    // This captures WinUI's GDI painting, not the final DWM-composited border color,
    // so screen occlusion and DWM timing do not affect the result.
    std::pair<COLORREF, COLORREF> GetColorsForEraseBackgroundMessage(HWND windowHandle)
    {
        // Use the screen's device context (DC) to create a compatible off-screen drawing context.
        const HDC screenDC = ::GetDC(nullptr);
        VERIFY_IS_TRUE(screenDC != nullptr);
        auto releaseScreenDC = wil::scope_exit([&]() { ::ReleaseDC(nullptr, screenDC); });
        wil::unique_hdc memoryDC(::CreateCompatibleDC(screenDC));
        VERIFY_IS_TRUE(memoryDC != nullptr);

        // Create a 1x2, 32-bit bitmap; negative height puts row 0 at the top.
        BITMAPINFO bitmapInfo{};
        bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmapInfo.bmiHeader.biWidth = 1;
        bitmapInfo.bmiHeader.biHeight = -2;
        bitmapInfo.bmiHeader.biPlanes = 1;
        bitmapInfo.bmiHeader.biBitCount = 32;
        bitmapInfo.bmiHeader.biCompression = BI_RGB;
        void* pixels = nullptr;
        wil::unique_hbitmap bitmap(::CreateDIBSection(screenDC, &bitmapInfo, DIB_RGB_COLORS, &pixels, nullptr, 0));
        VERIFY_IS_TRUE(bitmap != nullptr);
        VERIFY_IS_TRUE(pixels != nullptr);

        // Select our bitmap as the drawing target, then restore the old one before cleanup.
        const HGDIOBJ previousBitmap = ::SelectObject(memoryDC.get(), bitmap.get());
        VERIFY_IS_TRUE(previousBitmap != nullptr && previousBitmap != HGDI_ERROR);
        auto restoreBitmap = wil::scope_exit([&]() { ::SelectObject(memoryDC.get(), previousBitmap); });

        // Start with magenta so any pixel the erase handler leaves untouched fails the test.
        VERIFY_IS_TRUE(!!::SetPixelV(memoryDC.get(), 0, 0, RGB(255, 0, 255)));
        VERIFY_IS_TRUE(!!::SetPixelV(memoryDC.get(), 0, 1, RGB(255, 0, 255)));

        // Ask the window to erase into our bitmap instead of its on-screen client area.
        VERIFY_ARE_EQUAL(static_cast<LRESULT>(1),
            ::SendMessageW(windowHandle, WM_ERASEBKGND, reinterpret_cast<WPARAM>(memoryDC.get()), 0));

        const COLORREF top = ::GetPixel(memoryDC.get(), 0, 0);
        const COLORREF below = ::GetPixel(memoryDC.get(), 0, 1);
        VERIFY_ARE_NOT_EQUAL(CLR_INVALID, top);
        VERIFY_ARE_NOT_EQUAL(CLR_INVALID, below);
        return { top, below };
    }

    // Reads one pixel, including alpha, from the GDI surface that DWM blends for this window. x and y are relative to the
    // window's top-left corner, so this can read the frame as well as the client area.
    DWORD GetWindowSurfacePixel(HWND windowHandle, int x, int y)
    {
        auto windowDC = wil::GetWindowDC(windowHandle);
        VERIFY_IS_TRUE(windowDC != nullptr);
        wil::unique_hdc memoryDC(::CreateCompatibleDC(windowDC.get()));
        VERIFY_IS_TRUE(memoryDC != nullptr);

        BITMAPINFO bitmapInfo{};
        bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmapInfo.bmiHeader.biWidth = 1;
        bitmapInfo.bmiHeader.biHeight = 1;
        bitmapInfo.bmiHeader.biPlanes = 1;
        bitmapInfo.bmiHeader.biBitCount = 32;
        bitmapInfo.bmiHeader.biCompression = BI_RGB;
        void* pixels = nullptr;
        wil::unique_hbitmap bitmap(::CreateDIBSection(windowDC.get(), &bitmapInfo, DIB_RGB_COLORS, &pixels, nullptr, 0));
        VERIFY_IS_TRUE(bitmap != nullptr && pixels != nullptr);
        *static_cast<DWORD*>(pixels) = 0xFFFF00FF;

        auto selectBitmap = wil::SelectObject(memoryDC.get(), bitmap.get());
        VERIFY_IS_TRUE(!!::BitBlt(memoryDC.get(), 0, 0, 1, 1, windowDC.get(), x, y, SRCCOPY));
        ::GdiFlush();
        return *static_cast<DWORD*>(pixels);
    }

    DWORD GetClientSurfacePixel(HWND windowHandle)
    {
        RECT windowRect{};
        RECT clientRect{};
        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &windowRect));
        VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &clientRect));
        POINT point{ clientRect.right / 2, clientRect.bottom / 2 };
        VERIFY_IS_TRUE(!!::ClientToScreen(windowHandle, &point));
        return GetWindowSurfacePixel(windowHandle, point.x - windowRect.left, point.y - windowRect.top);
    }

    bool IsDwmFrameRenderingEnabled(HWND windowHandle)
    {
        BOOL enabled = FALSE;
        VERIFY_SUCCEEDED(::DwmGetWindowAttribute(windowHandle, DWMWA_NCRENDERING_ENABLED, &enabled, sizeof(enabled)));
        return !!enabled;
    }

    void VerifyFrameIsTransparent(HWND windowHandle)
    {
        RECT rect{};
        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &rect));
        const int width = rect.right - rect.left;
        const int height = rect.bottom - rect.top;
        VERIFY_ARE_EQUAL(0u, GetWindowSurfacePixel(windowHandle, width / 2, 0), L"Top edge");
        VERIFY_ARE_EQUAL(0u, GetWindowSurfacePixel(windowHandle, 0, height / 2), L"Left edge");
        VERIFY_ARE_EQUAL(0u, GetWindowSurfacePixel(windowHandle, width - 1, height / 2), L"Right edge");
        VERIFY_ARE_EQUAL(0u, GetWindowSurfacePixel(windowHandle, width / 2, height - 1), L"Bottom edge");
    }

    void SetDwmFramePolicy(HWND windowHandle, DWMNCRENDERINGPOLICY policy)
    {
        VERIFY_SUCCEEDED(::DwmSetWindowAttribute(windowHandle, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy)));
    }

    // Runs an action, once, the next time a window on the calling thread receives a message.
    class ScopedMessageAction
    {
    public:
        ScopedMessageAction(HWND hwnd, UINT message, std::function<void()> action) :
            m_hwnd(hwnd), m_message(message), m_action(std::move(action))
        {
            VERIFY_IS_TRUE(!!::SetWindowSubclass(m_hwnd, &SubclassProc, 1, reinterpret_cast<DWORD_PTR>(this)));
        }

        ~ScopedMessageAction()
        {
            ::RemoveWindowSubclass(m_hwnd, &SubclassProc, 1);
        }

        bool HasRun() const { return m_hasRun; }

    private:
        static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data)
        {
            auto self = reinterpret_cast<ScopedMessageAction*>(data);
            if (message == self->m_message && !self->m_hasRun)
            {
                self->m_hasRun = true;
                self->m_action();
                if (!::IsWindow(hwnd))
                {
                    return 0;
                }
            }
            return ::DefSubclassProc(hwnd, message, wParam, lParam);
        }

        const HWND m_hwnd;
        const UINT m_message;
        const std::function<void()> m_action;
        bool m_hasRun = false;
    };

    wil::unique_hwnd CreateChildWindow(HWND parent)
    {
        wil::unique_hwnd child(::CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD | WS_VISIBLE, 0, 0, 20, 20, parent, nullptr, nullptr, nullptr));
        VERIFY_IS_TRUE(child != nullptr);
        return child;
    }

    void LogWindowGeometry(const wchar_t* label, HWND windowHandle, xaml::Window^ window)
    {
        RECT outerRect{};
        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerRect));

        RECT clientRect{};
        VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &clientRect));

        const UINT dpi = ::GetDpiForWindow(windowHandle);
        const double scale = static_cast<double>(dpi) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
        const double outerWidthInDips = static_cast<double>(outerRect.right - outerRect.left) / scale;
        const double outerHeightInDips = static_cast<double>(outerRect.bottom - outerRect.top) / scale;
        const double clientWidthInDips = static_cast<double>(clientRect.right - clientRect.left) / scale;
        const double clientHeightInDips = static_cast<double>(clientRect.bottom - clientRect.top) / scale;
#ifdef MUX_PRERELEASE
        const double windowWidth = window->Width;
        const double windowHeight = window->Height;
#else
        const double windowWidth = 0;
        const double windowHeight = 0;
#endif // MUX_PRERELEASE

        LOG_OUTPUT(
            L"%s: outerPx=(%ld,%ld)-(%ld,%ld) outerDips=%fx%f clientPx=%ldx%ld clientDips=%fx%f Window=%fx%f outerMinusWindow=%fx%f",
            label,
            outerRect.left,
            outerRect.top,
            outerRect.right,
            outerRect.bottom,
            outerWidthInDips,
            outerHeightInDips,
            clientRect.right - clientRect.left,
            clientRect.bottom - clientRect.top,
            clientWidthInDips,
            clientHeightInDips,
            windowWidth,
            windowHeight,
            outerWidthInDips - windowWidth,
            outerHeightInDips - windowHeight);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    bool WindowIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WindowIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WindowIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void WindowIntegrationTests::CanHideAndShowWindow()
    {
        TestCleanupWrapper cleanup;

        auto visibilityChangedEvent = std::make_shared<Event>();
        auto visibilityChangedRegistration = CreateSafeEventRegistration(xaml::Window, VisibilityChanged);

        bool expectedVisibility = false;

        RunOnUIThread([&]()
        {
            visibilityChangedRegistration.Attach(xaml::Window::Current,
                ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowVisibilityChangedEventArgs^>([&](Platform::Object^, Microsoft::UI::Xaml::WindowVisibilityChangedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Visibility changed - window is now %s.", (e->Visible ? L"visible" : L"hidden"));
                    VERIFY_ARE_EQUAL(expectedVisibility, e->Visible);
                    visibilityChangedEvent->Set();
                }));

            LOG_OUTPUT(L"Hiding the window.");
            TestServices::WindowHelper->HideWindow();
        });

        visibilityChangedEvent->WaitForDefault();
        expectedVisibility = true;

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Showing the window.");
            TestServices::WindowHelper->ShowWindow();
        });

        visibilityChangedEvent->WaitForDefault();
    }

    void WindowIntegrationTests::CanGetSetTitle()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto window = ref new xaml::Window();
            auto windowCleanup = wil::scope_exit([&]()
            {
                window->Close();
            });
            Platform::String^ newTitle = ref new Platform::String(L"This is the new test title for UWP Window");
            Platform::String^ newTitle2 = ref new Platform::String(L"This is another new test title for UWP Window: 123456");

            LOG_OUTPUT(L"Getting the Window Title...");
            auto currentTitle = window->Title;
            LOG_OUTPUT(L"Retrieved default Window Title: %s", currentTitle->Data());

            LOG_OUTPUT(L"Setting the Window Title: %s", newTitle->Data());
            window->Title = newTitle;

            LOG_OUTPUT(L"Getting the Window Title...");
            currentTitle = window->Title;
            LOG_OUTPUT(L"Retrieved Window Title: %s", currentTitle->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(currentTitle, newTitle) == 0);

            LOG_OUTPUT(L"Setting the Window Title: %s", newTitle2->Data());
            window->Title = newTitle2;

            LOG_OUTPUT(L"Getting the Window Title...");
            currentTitle = window->Title;
            LOG_OUTPUT(L"Retrieved Window Title: %s", currentTitle->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(currentTitle, newTitle2) == 0);
        });
    }

    void WindowIntegrationTests::CanMoveWindow()
    {
        TestCleanupWrapper cleanup;

        wf::Rect expectedWindowBounds = {200, 200, 300, 400};

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Moving window to (%.2f, %.2f, %.2f, %.2f).",
                expectedWindowBounds.X,
                expectedWindowBounds.Y,
                expectedWindowBounds.Width,
                expectedWindowBounds.Height);

            TestServices::WindowHelper->MoveWindow((int)expectedWindowBounds.X, (int)expectedWindowBounds.Y, (int)expectedWindowBounds.Width, (int)expectedWindowBounds.Height);
            auto windowBounds = TestServices::WindowHelper->WindowBounds;

            LOG_OUTPUT(L"Expected window bounds: (%.2f, %.2f, %.2f, %.2f)",
                expectedWindowBounds.X,
                expectedWindowBounds.Y,
                expectedWindowBounds.Width,
                expectedWindowBounds.Height);

            LOG_OUTPUT(L"Actual window bounds:   (%.2f, %.2f, %.2f, %.2f)",
                windowBounds.X,
                windowBounds.Y,
                windowBounds.Width,
                windowBounds.Height);

            VERIFY_IS_TRUE(ControlHelper::AreClose(expectedWindowBounds.X, windowBounds.X, 2 /*tolerance*/));
            VERIFY_IS_TRUE(ControlHelper::AreClose(expectedWindowBounds.Y, windowBounds.Y, 2 /*tolerance*/));
            VERIFY_IS_TRUE(ControlHelper::AreClose(expectedWindowBounds.Width, windowBounds.Width, 2 /*tolerance*/));
            VERIFY_IS_TRUE(ControlHelper::AreClose(expectedWindowBounds.Height, windowBounds.Height, 2 /*tolerance*/));
        });
    }

    void WindowIntegrationTests::SetTitleInMarkup()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^> (xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  Title='Test Window Title'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Check the Window.Title property -----");
            LOG_OUTPUT(L"Window->Title = %s", window1->Title->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(window1->Title, "Test Window Title") == 0);

            LOG_OUTPUT(L"----- Check the HWND's text -----");
            IWindowNative* windowNative = nullptr;
            auto hr = reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(__uuidof(IWindowNative), (void**)&windowNative);
            VERIFY_SUCCEEDED(hr);

            HWND windowHandle = nullptr;
            hr = windowNative->get_WindowHandle(&windowHandle);
            VERIFY_SUCCEEDED(hr);

            windowNative->Release();
            windowNative = nullptr;

            wchar_t buffer[128] = {};
            GetWindowText(windowHandle, buffer, ARRAYSIZE(buffer));
            LOG_OUTPUT(L"GetWindowText = %s", buffer);
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(ref new Platform::String(buffer), "Test Window Title") == 0);
        });
    }

    void WindowIntegrationTests::SetSystemBackdropInMarkup()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        xaml_controls::StackPanel^ rootPanel;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^> (xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <Window.SystemBackdrop>"
                L"    <DesktopAcrylicBackdrop/>"
                L"  </Window.SystemBackdrop>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            rootPanel = safe_cast<xaml_controls::StackPanel^>(window1->Content);
            
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Check the Window.SystemBackdrop property -----");
            auto systemBackdrop = window1->SystemBackdrop;
            VERIFY_IS_NOT_NULL(systemBackdrop);
            VERIFY_IS_NOT_NULL(safe_cast<xaml_media::DesktopAcrylicBackdrop^>(systemBackdrop)); // must be DesktopAcrylicBackdrop

            LOG_OUTPUT(L"----- Get the ICompositionSupportsSystemBackdrop for the window and verify if a brush is set -----");
            auto compositionSupportsSystemBackdrop = safe_cast<Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^>(window1.get());
            VERIFY_IS_NOT_NULL(compositionSupportsSystemBackdrop);

            auto systemBackdropBrush = compositionSupportsSystemBackdrop->SystemBackdrop;
            VERIFY_IS_NOT_NULL(systemBackdropBrush);
        });
    }

    // - Check top offsets and erase colors across title-bar, presenter, and border changes.
    // - Windows 10: paint eligible top rows black for DWM.
    // - Windows 11: use normal background erasing; DWM handles the border.
    // - Deliberately test GDI output in memory, not DWM pixels in a screenshot.
    //   Screenshots depend on occlusion and composition timing.
    void WindowIntegrationTests::WindowTopBorderPainting()
    {
        TestCleanupWrapper cleanup;
        const COLORREF borderColor = RGB(0, 0, 0);

        for (const bool ecitbBeforeActivation : { false, true })
        {
            for (const bool useAppWindow : { false, true })
            {
                LOG_OUTPUT(L"ECITB entry point: %s, before activation: %d",
                    useAppWindow ? L"AppWindow" : L"Window", ecitbBeforeActivation);
                WindowAutoCloser window;
                HWND windowHandle = nullptr;
                const COLORREF backgroundColor = RGB(255, 255, 255);
                // Windows 11 starts at build 22000; only Windows 10 needs the workaround.
                const bool needsDwmWorkaround = !IsOSBuildAtLeast(22000);
                auto setECITBOnUIThread = [&](bool value)
                {
                    if (useAppWindow)
                    {
                        window->AppWindow->TitleBar->ExtendsContentIntoTitleBar = value;
                    }
                    else
                    {
                        window->ExtendsContentIntoTitleBar = value;
                    }
                };
                RunOnUIThread([&]()
                {
                    window.Attach(ref new xaml::Window());
                    auto content = ref new xaml_controls::Grid();
                    content->RequestedTheme = xaml::ElementTheme::Light;
                    window->Content = content;
                    if (ecitbBeforeActivation)
                    {
                        setECITBOnUIThread(true);
                    }
                    window->Activate();
                    windowHandle = GetWindowHandle(window.get());

                    LOG_OUTPUT(L"DWM top-border workaround required: %d", needsDwmWorkaround);
                });
                TestServices::WindowHelper->WaitForIdle();
                auto verifyPainting = [&](int expectedOffset, bool hasNativeBorder)
                {
                    RunOnUIThread([&]()
                    {
                        const int actualOffset = GetDesktopChildSiteBridgeTopOffset(windowHandle);
                        LOG_OUTPUT(L"Top-border state: Window ECITB=%d AppWindow ECITB=%d presenter=%d style=0x%08x exStyle=0x%08x nativeBorder=%d expectedOffset=%d actualOffset=%d",
                            window->ExtendsContentIntoTitleBar, window->AppWindow->TitleBar->ExtendsContentIntoTitleBar,
                            static_cast<int>(window->AppWindow->Presenter->Kind),
                            static_cast<DWORD>(::GetWindowLongPtrW(windowHandle, GWL_STYLE)),
                            static_cast<DWORD>(::GetWindowLongPtrW(windowHandle, GWL_EXSTYLE)),
                            hasNativeBorder, expectedOffset, actualOffset);
                        VERIFY_ARE_EQUAL(expectedOffset, actualOffset);
                        const auto colors = GetColorsForEraseBackgroundMessage(windowHandle);
                        const bool paintBorder = needsDwmWorkaround && hasNativeBorder && expectedOffset != 0;
                        VERIFY_ARE_EQUAL(paintBorder ? borderColor : backgroundColor, colors.first, L"Top row");
                        VERIFY_ARE_EQUAL(backgroundColor, colors.second, L"Background below the top row");
                    });
                };
                auto setECITB = [&](bool value)
                {
                    RunOnUIThread([&]()
                    {
                        setECITBOnUIThread(value);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                };

                const int extendedOffset = useAppWindow ? 0 : 1;
                verifyPainting(ecitbBeforeActivation ? extendedOffset : 0, true);
                setECITB(true);
                verifyPainting(extendedOffset, true);
                // Exercise the no-change path as well as the initial margin update.
                setECITB(true);
                verifyPainting(extendedOffset, true);
                if (!useAppWindow)
                {
                    RunOnUIThread([&]() { ::ShowWindow(windowHandle, SW_MAXIMIZE); });
                    TestServices::WindowHelper->WaitForIdle();
                    verifyPainting(0, true);
                    RunOnUIThread([&]() { ::ShowWindow(windowHandle, SW_RESTORE); });
                    TestServices::WindowHelper->WaitForIdle();
                    verifyPainting(1, true);
                }

                RunOnUIThread([&]()
                {
                    window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
                });
                TestServices::WindowHelper->WaitForIdle();
                // FullScreen has no native frame, so XAML covers the whole screen (#12138).
                verifyPainting(0, false);
                setECITB(false);
                verifyPainting(0, false);
                setECITB(true);
                verifyPainting(0, false);
                RunOnUIThread([&]()
                {
                    window->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Overlapped);
                });
                TestServices::WindowHelper->WaitForIdle();
                verifyPainting(extendedOffset, true);

                for (const bool hasBorder : { false, true })
                {
                    RunOnUIThread([&]()
                    {
                        auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
                        presenter->SetBorderAndTitleBar(hasBorder, false);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                    verifyPainting(extendedOffset, hasBorder);
                    setECITB(false);
                    verifyPainting(hasBorder ? 0 : extendedOffset, hasBorder);
                    setECITB(true);
                    verifyPainting(extendedOffset, hasBorder);
                    RunOnUIThread([&]()
                    {
                        auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
                        presenter->SetBorderAndTitleBar(true, true);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                    verifyPainting(extendedOffset, true);
                }

                // A borderless, non-resizable Overlapped window keeps a frame style,
                // so it keeps the one-pixel offset.
                RunOnUIThread([&]()
                {
                    auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
                    presenter->IsResizable = false;
                    presenter->SetBorderAndTitleBar(false, false);
                });
                TestServices::WindowHelper->WaitForIdle();
                verifyPainting(extendedOffset, false);
                RunOnUIThread([&]()
                {
                    auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
                    presenter->SetBorderAndTitleBar(true, true);
                    presenter->IsResizable = true;
                });
                TestServices::WindowHelper->WaitForIdle();
                verifyPainting(extendedOffset, true);

                setECITB(false);
                verifyPainting(0, true);
            }
        }
    }

#ifdef MUX_PRERELEASE
    void WindowIntegrationTests::CanGetSetWindowWidthHeight()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        // Try a couple of distinct sizes to make sure we are actually moving the values around
        // rather than just reading back a default that happens to match.
        const double firstWidth = 400.0;
        const double firstHeight = 300.0;
        const double secondWidth = 640.0;
        const double secondHeight = 480.0;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^> (xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Setting Window->Width=%f, Window->Height=%f", firstWidth, firstHeight);
            window1->Width = firstWidth;
            window1->Height = firstHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double actualWidth = window1->Width;
            const double actualHeight = window1->Height;
            const auto bounds = window1->Bounds;
            LOG_OUTPUT(L"Read back Width=%f, Height=%f", actualWidth, actualHeight);
            LOG_OUTPUT(L"Bounds: (%f, %f, %f, %f)", bounds.X, bounds.Y, bounds.Width, bounds.Height);

            VERIFY_ARE_EQUAL(std::lround(firstWidth), std::lround(actualWidth));
            VERIFY_ARE_EQUAL(std::lround(firstHeight), std::lround(actualHeight));
            VERIFY_ARE_EQUAL(std::lround(actualWidth), std::lround(bounds.Width));
            VERIFY_ARE_EQUAL(std::lround(actualHeight), std::lround(bounds.Height));
        });

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Setting Window->Width=%f, Window->Height=%f", secondWidth, secondHeight);
            window1->Width = secondWidth;
            window1->Height = secondHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double actualWidth = window1->Width;
            const double actualHeight = window1->Height;
            LOG_OUTPUT(L"Read back Width=%f, Height=%f", actualWidth, actualHeight);

            VERIFY_ARE_EQUAL(std::lround(secondWidth), std::lround(actualWidth));
            VERIFY_ARE_EQUAL(std::lround(secondHeight), std::lround(actualHeight));
        });
    }

    void WindowIntegrationTests::WindowWidthHeightBeforeActivationUsesFinalConfiguration()
    {
        TestCleanupWrapper cleanup;
        const double requestedWidth = 601.123456789;
        const double requestedHeight = 401.987654321;
        const Microsoft::UI::Windowing::AppWindowPresenterKind presenters[] = {
            Microsoft::UI::Windowing::AppWindowPresenterKind::Default,
            Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen,
            Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay };

        for (const auto presenter : presenters)
        {
            for (const bool extend : { false, true })
            {
                LOG_OUTPUT(L"Initial presenter=%d, final title-bar extension=%d", static_cast<int>(presenter), extend);
                WindowAutoCloser window1;
                HWND windowHandle = nullptr;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    window1->Content = ref new xaml_controls::Grid();
                    window1->ExtendsContentIntoTitleBar = !extend;
                    Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                    VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                    VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));

                    const auto boundsBefore = window1->Bounds;
                    VERIFY_IS_TRUE(std::isfinite(window1->Width) && std::isfinite(window1->Height));
                    VERIFY_ARE_EQUAL(static_cast<double>(boundsBefore.Width), window1->Width);
                    VERIFY_ARE_EQUAL(static_cast<double>(boundsBefore.Height), window1->Height);

                    window1->Width = requestedWidth - 25.0;
                    window1->Width = requestedWidth;
                    VERIFY_ARE_EQUAL(static_cast<double>(boundsBefore.Height), window1->Height);
                    window1->Height = requestedHeight - 25.0;
                    window1->Height = requestedHeight;
                    VERIFY_ARE_EQUAL(requestedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(requestedHeight, window1->Height);
                    VERIFY_ARE_EQUAL(boundsBefore.Width, window1->Bounds.Width);
                    VERIFY_ARE_EQUAL(boundsBefore.Height, window1->Bounds.Height);
                    VERIFY_IS_FALSE(!!::IsWindowVisible(windowHandle));

                    RECT outerBefore{}, outerAfter{};
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerBefore));
                    window1->ExtendsContentIntoTitleBar = extend;
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerAfter));
                    VERIFY_IS_TRUE(!!::EqualRect(&outerBefore, &outerAfter),
                        L"Title-bar toggles must not apply pending Height before activation");
                    window1->AppWindow->SetPresenter(presenter);
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(requestedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(requestedHeight, window1->Height);
                    window1->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                if (presenter != Microsoft::UI::Windowing::AppWindowPresenterKind::Default)
                {
                    RunOnUIThread([&]()
                    {
                        VERIFY_ARE_EQUAL(presenter, window1->AppWindow->Presenter->Kind);
                        VERIFY_ARE_EQUAL(requestedWidth, window1->Width);
                        VERIFY_ARE_EQUAL(requestedHeight, window1->Height);
                        VERIFY_IS_TRUE(std::abs(window1->Bounds.Width - requestedWidth) > 2.0 ||
                            std::abs(window1->Bounds.Height - requestedHeight) > 2.0,
                            L"Activation in a non-sizing presenter must not apply the pending size");
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }

                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(extend, window1->ExtendsContentIntoTitleBar);
                    RECT client{};
                    VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &client));
                    const double scale = static_cast<double>(::GetDpiForWindow(windowHandle)) / USER_DEFAULT_SCREEN_DPI;
                    VERIFY_ARE_EQUAL(std::lround(requestedWidth * scale), client.right - client.left);
                    VERIFY_ARE_EQUAL(std::lround(requestedHeight * scale), client.bottom - client.top);
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Width), window1->Width);
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), window1->Height);

                    // Once applied, a pending request must not mask a later native resize.
                    RECT outer{};
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outer));
                    VERIFY_IS_TRUE(!!::SetWindowPos(windowHandle, nullptr, 0, 0,
                        outer.right - outer.left + 37, outer.bottom - outer.top + 23,
                        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
                    VERIFY_IS_TRUE(std::abs(window1->Width - requestedWidth) > 2.0);
                    VERIFY_IS_TRUE(std::abs(window1->Height - requestedHeight) > 2.0);
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Width), window1->Width);
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), window1->Height);
                });
            }
        }
    }

    void WindowIntegrationTests::WindowWidthHeightSettersPreserveOtherAxis()
    {
        TestCleanupWrapper cleanup;
        enum class SizingState { Restored, Minimized, Maximized, FullScreen, CompactOverlay };
        const SizingState states[] = { SizingState::Restored, SizingState::Minimized,
            SizingState::Maximized, SizingState::FullScreen, SizingState::CompactOverlay };
        const double requestedWidth = 641.625;
        const double requestedHeight = 421.375;

        for (const auto state : states)
        {
            for (const bool extend : { false, true })
            {
                LOG_OUTPUT(L"Single-axis sizing state=%d, title-bar extension=%d", static_cast<int>(state), extend);
                WindowAutoCloser window1;
                HWND windowHandle = nullptr;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    window1->Content = ref new xaml_controls::Grid();
                    window1->ExtendsContentIntoTitleBar = extend;
                    window1->Width = 500.0;
                    window1->Height = 300.0;
                    Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                    VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                    VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
                    window1->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    switch (state)
                    {
                    case SizingState::Minimized:
                        ::ShowWindow(windowHandle, SW_MINIMIZE);
                        break;
                    case SizingState::Maximized:
                        ::ShowWindow(windowHandle, SW_MAXIMIZE);
                        break;
                    case SizingState::FullScreen:
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
                        break;
                    case SizingState::CompactOverlay:
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay);
                        break;
                    case SizingState::Restored:
                        break;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                for (const bool setWidth : { true, false })
                {
                    RunOnUIThread([&]()
                    {
                        RECT outerBefore{}, outerAfter{}, clientBefore{}, clientAfter{};
                        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerBefore));
                        VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &clientBefore));
                        const double otherAxisBefore = setWidth ? window1->Height : window1->Width;
                        const auto presenterBefore = window1->AppWindow->Presenter->Kind;
                        const bool minimizedBefore = !!::IsIconic(windowHandle);
                        const bool maximizedBefore = !!::IsZoomed(windowHandle);
                        if (setWidth)
                        {
                            window1->Width = requestedWidth;
                        }
                        else
                        {
                            window1->Height = requestedHeight;
                        }
                        VERIFY_ARE_EQUAL(otherAxisBefore, setWidth ? window1->Height : window1->Width,
                            L"A single-axis request must leave the other restored dimension unchanged");
                        VERIFY_IS_TRUE(std::abs((setWidth ? window1->Width : window1->Height) -
                            (setWidth ? requestedWidth : requestedHeight)) <= 2.0);
                        VERIFY_ARE_EQUAL(presenterBefore, window1->AppWindow->Presenter->Kind);
                        VERIFY_ARE_EQUAL(minimizedBefore, !!::IsIconic(windowHandle));
                        VERIFY_ARE_EQUAL(maximizedBefore, !!::IsZoomed(windowHandle));
                        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerAfter));

                        if (state == SizingState::Restored)
                        {
                            VERIFY_ARE_EQUAL(outerBefore.left, outerAfter.left);
                            VERIFY_ARE_EQUAL(outerBefore.top, outerAfter.top);
                            VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &clientAfter));
                            const double scale = static_cast<double>(::GetDpiForWindow(windowHandle)) / USER_DEFAULT_SCREEN_DPI;
                            VERIFY_ARE_EQUAL(std::lround((setWidth ? requestedWidth : requestedHeight) * scale),
                                setWidth ? clientAfter.right - clientAfter.left : clientAfter.bottom - clientAfter.top,
                                L"The setter must resize synchronously using the current DPI");
                            VERIFY_ARE_EQUAL(setWidth ? clientBefore.bottom - clientBefore.top : clientBefore.right - clientBefore.left,
                                setWidth ? clientAfter.bottom - clientAfter.top : clientAfter.right - clientAfter.left);
                            VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Width), window1->Width);
                            VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), window1->Height);
                        }
                        else
                        {
                            VERIFY_IS_TRUE(!!::EqualRect(&outerBefore, &outerAfter),
                                L"A non-restored window must not resize or move when setting the restored size");
                        }
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }

                RunOnUIThread([&]()
                {
                    if (state == SizingState::Minimized || state == SizingState::Maximized)
                    {
                        ::ShowWindow(windowHandle, SW_RESTORE);
                    }
                    else if (state != SizingState::Restored)
                    {
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(std::abs(requestedWidth - window1->Bounds.Width) <= 2.0);
                    VERIFY_IS_TRUE(std::abs(requestedHeight - window1->Bounds.Height) <= 2.0);
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Width), window1->Width);
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), window1->Height);
                });
            }
        }
    }

    void WindowIntegrationTests::SetWindowWidthHeightInMarkup()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        // The spec calls out setting the initial Window size in XAML
        // markup as a primary scenario. Width/Height are plain WinRT properties, so
        // the XAML parser sets them on the <Window> element just like Title.
        const double markupWidth = 640.0;
        const double markupHeight = 480.0;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^> (xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  Width='640' Height='480'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double actualWidth = window1->Width;
            const double actualHeight = window1->Height;
            const auto bounds = window1->Bounds;
            LOG_OUTPUT(L"Markup-set size read back: Width=%f, Height=%f", actualWidth, actualHeight);
            LOG_OUTPUT(L"Bounds: (%f, %f, %f, %f)", bounds.X, bounds.Y, bounds.Width, bounds.Height);

            // The markup values should have driven the client-area size.
            VERIFY_ARE_EQUAL(std::lround(markupWidth), std::lround(actualWidth));
            VERIFY_ARE_EQUAL(std::lround(markupHeight), std::lround(actualHeight));

            // In the Normal state, Width/Height equal Bounds.
            VERIFY_ARE_EQUAL(std::lround(actualWidth), std::lround(bounds.Width));
            VERIFY_ARE_EQUAL(std::lround(actualHeight), std::lround(bounds.Height));
        });
    }

    void WindowIntegrationTests::WindowWidthHeightRejectsInvalidValues()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^> (xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            const double inf = std::numeric_limits<double>::infinity();
            const double negInf = -std::numeric_limits<double>::infinity();

            // Width
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Width = -1.0, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Width = nan, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Width = inf, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Width = negInf, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });

            // Height
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Height = -1.0, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Height = nan, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Height = inf, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->Height = negInf, Platform::Exception^, [](Platform::Exception^ ex){ return ex->HResult == E_INVALIDARG; });

            // The E_INVALIDARG carries a specific, developer-friendly message (originated via
            // RoOriginateError), not just the generic "The parameter is incorrect." Both Width and
            // Height share the message, so a substring check keeps this robust.
            const wchar_t* expectedPhrase = L"finite number";
            auto verifyHelpfulMessage = [&](const wchar_t* axis, auto setter)
            {
                bool threw = false;
                try
                {
                    setter();
                }
                catch (Platform::Exception^ ex)
                {
                    threw = true;
                    VERIFY_ARE_EQUAL(E_INVALIDARG, ex->HResult);

                    Platform::String^ message = ex->Message;
                    LOG_OUTPUT(L"%s error message: \"%s\"", axis, message ? message->Data() : L"(null)");
                    VERIFY_IS_NOT_NULL(message, L"Exception should carry a message");
                    VERIFY_IS_TRUE(wcsstr(message->Data(), expectedPhrase) != nullptr,
                        L"Error message should explain the value constraint, not be a generic COM error");
                }
                VERIFY_IS_TRUE(threw, L"Setting an invalid value should throw");
            };
            verifyHelpfulMessage(L"Width", [&]() { window1->Width = nan; });
            verifyHelpfulMessage(L"Height", [&]() { window1->Height = nan; });

            // Zero is allowed per spec - the OS may clamp to a minimum tracking size.
            LOG_OUTPUT(L"Setting Width=0, Height=0 (should not throw)");
            window1->Width = 0.0;
            window1->Height = 0.0;
        });
    }

    void WindowIntegrationTests::WindowWidthHeightClampsLargeFiniteValues()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        constexpr int maxOuterSize = 65535;

        struct SizeTestCase
        {
            double requestedClientDips;
            int expectedOuterPixels;
        };

        for (const bool extend : { false, true })
        {
            WindowAutoCloser window1;
            HWND windowHandle = nullptr;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->ExtendsContentIntoTitleBar = extend;
                window1->Width = 320.0;
                window1->Height = 240.0;
                // Keep the rendered window small. Observe the native request before these limits apply.
                window1->MaxWidth = 480.0;
                window1->MaxHeight = 360.0;
                Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            for (const bool setWidth : { true, false })
            {
                std::vector<SizeTestCase> cases;
                RunOnUIThread([&]()
                {
                    window1->Width = 320.0;
                    window1->Height = 240.0;

                    RECT initialOuter{}, initialClient{};
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &initialOuter));
                    VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &initialClient));
                    const int chrome = setWidth ?
                        (initialOuter.right - initialOuter.left) - (initialClient.right - initialClient.left) :
                        (initialOuter.bottom - initialOuter.top) - (initialClient.bottom - initialClient.top);
                    const double scale = static_cast<double>(::GetDpiForWindow(windowHandle)) / USER_DEFAULT_SCREEN_DPI;
                    VERIFY_IS_GREATER_THAN(scale, 0.0);

                    cases = {
                        { (maxOuterSize - 1.0 - chrome) / scale, maxOuterSize - 1 },
                        { (maxOuterSize - chrome) / scale, maxOuterSize },
                        { (maxOuterSize + 1.0 - chrome) / scale, maxOuterSize },
                        { 1.0e18, maxOuterSize },
                        { (std::numeric_limits<double>::max)(), maxOuterSize }
                    };
                });

                for (const auto& testCase : cases)
                {
                    RunOnUIThread([&]()
                    {
                        window1->AppWindow->SetPresenter(AppWindowPresenterKind::Default);
                        window1->Width = 320.0;
                        window1->Height = 240.0;

                        LOG_OUTPUT(L"Large finite %s: request=%g DIPs, expected outer=%d px, title-bar extension=%d",
                            setWidth ? L"Width" : L"Height", testCase.requestedClientDips, testCase.expectedOuterPixels, extend);
                        RECT outerBefore{}, outerAfter{};
                        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerBefore));
                        const double otherAxisBefore = setWidth ? window1->Height : window1->Width;

                        SIZE nativeRequest{ -1, -1 };
                        const SUBCLASSPROC observeSize = [](HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                            UINT_PTR, DWORD_PTR data) -> LRESULT
                        {
                            if (message == WM_WINDOWPOSCHANGING)
                            {
                                const auto position = reinterpret_cast<const WINDOWPOS*>(lParam);
                                if ((position->flags & SWP_NOSIZE) == 0)
                                {
                                    auto request = reinterpret_cast<SIZE*>(data);
                                    if (request->cx == -1 && request->cy == -1)
                                    {
                                        request->cx = position->cx;
                                        request->cy = position->cy;
                                    }
                                }
                            }
                            return ::DefSubclassProc(hwnd, message, wParam, lParam);
                        };
                        VERIFY_IS_TRUE(!!::SetWindowSubclass(windowHandle, observeSize, 0, reinterpret_cast<DWORD_PTR>(&nativeRequest)));
                        auto removeSubclass = wil::scope_exit([&]()
                        {
                            ::RemoveWindowSubclass(windowHandle, observeSize, 0);
                        });

                        auto setRequestedSize = [&]()
                        {
                            if (setWidth)
                            {
                                window1->Width = testCase.requestedClientDips;
                            }
                            else
                            {
                                window1->Height = testCase.requestedClientDips;
                            }
                        };
                        VERIFY_NO_THROW(setRequestedSize());

                        LOG_OUTPUT(L"Native request=%ldx%ld px", nativeRequest.cx, nativeRequest.cy);
                        VERIFY_ARE_EQUAL(testCase.expectedOuterPixels, setWidth ? nativeRequest.cx : nativeRequest.cy,
                            L"Clamp the outer physical-pixel request, not the client DIPs or the OS-realized size");
                        VERIFY_ARE_EQUAL(setWidth ? outerBefore.bottom - outerBefore.top : outerBefore.right - outerBefore.left,
                            setWidth ? nativeRequest.cy : nativeRequest.cx);
                        VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerAfter));
                        VERIFY_ARE_EQUAL(outerBefore.left, outerAfter.left);
                        VERIFY_ARE_EQUAL(outerBefore.top, outerAfter.top);
                        VERIFY_IS_GREATER_THAN(setWidth ? outerAfter.right - outerAfter.left : outerAfter.bottom - outerAfter.top, 0);
                        VERIFY_IS_LESS_THAN_OR_EQUAL(setWidth ? outerAfter.right - outerAfter.left : outerAfter.bottom - outerAfter.top, maxOuterSize);
                        VERIFY_ARE_EQUAL(otherAxisBefore, setWidth ? window1->Height : window1->Width);
                        VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Width), window1->Width);
                        VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), window1->Height);
                        // Read the restored cache before deferred size tracking can replace a huge request.
                        const auto appliedBounds = window1->Bounds;
                        window1->AppWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
                        VERIFY_ARE_EQUAL(static_cast<double>(appliedBounds.Width), window1->Width);
                        VERIFY_ARE_EQUAL(static_cast<double>(appliedBounds.Height), window1->Height);
                        window1->AppWindow->SetPresenter(AppWindowPresenterKind::Default);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
            }

            for (const bool setWidth : { true, false })
            {
                WindowAutoCloser maximizedWindow;
                HWND maximizedWindowHandle = nullptr;

                RunOnUIThread([&]()
                {
                    maximizedWindow.Attach(ref new xaml::Window());
                    maximizedWindow->Content = ref new xaml_controls::Grid();
                    maximizedWindow->ExtendsContentIntoTitleBar = extend;
                    maximizedWindow->Width = 320.0;
                    maximizedWindow->Height = 240.0;
                    Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                    VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(maximizedWindow.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                    VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&maximizedWindowHandle));
                    maximizedWindow->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    ::ShowWindow(maximizedWindowHandle, SW_MAXIMIZE);
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    if (setWidth)
                    {
                        maximizedWindow->Width = (std::numeric_limits<double>::max)();
                    }
                    else
                    {
                        maximizedWindow->Height = (std::numeric_limits<double>::max)();
                    }

                    WINDOWPLACEMENT placement{};
                    placement.length = sizeof(placement);
                    VERIFY_IS_TRUE(!!::GetWindowPlacement(maximizedWindowHandle, &placement));
                    VERIFY_ARE_EQUAL(
                        maxOuterSize,
                        setWidth ?
                            placement.rcNormalPosition.right - placement.rcNormalPosition.left :
                            placement.rcNormalPosition.bottom - placement.rcNormalPosition.top,
                        L"Large finite requests must also clamp the maximized window's restored size");
                });
            }
        }
    }

    void WindowIntegrationTests::WindowWidthHeightAfterClose()
    {
        TestCleanupWrapper cleanup;

        enum class CloseState { BeforeActivation, Restored, Minimized, Maximized, FullScreen, CompactOverlay };
        const CloseState states[] = { CloseState::BeforeActivation, CloseState::Restored, CloseState::Minimized,
            CloseState::Maximized, CloseState::FullScreen, CloseState::CompactOverlay };
        const double requestedWidth = 601.123456789;
        const double requestedHeight = 401.987654321;

        for (const auto state : states)
        {
            for (const bool setSize : { false, true })
            {
                LOG_OUTPUT(L"Close state=%d, explicit size=%d", static_cast<int>(state), setSize);
                WindowAutoCloser window1;
                auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
                int sizeChangedCount = 0;
                int sizeChangedCountAtClose = 0;
                double expectedWidth = 0.0;
                double expectedHeight = 0.0;
                HWND windowHandle = nullptr;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    window1->Content = ref new xaml_controls::Grid();
                    window1->ExtendsContentIntoTitleBar = setSize;
                    if (setSize)
                    {
                        window1->Width = 400.0;
                        window1->Height = 300.0;
                    }

                    Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                    VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                    VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));

                    if (state != CloseState::BeforeActivation)
                    {
                        window1->Activate();
                        // Resize outside the properties, as a user or AppWindow caller would.
                        window1->AppWindow->ResizeClient({ 560, 420 });
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    switch (state)
                    {
                    case CloseState::Minimized:
                        ::ShowWindow(windowHandle, SW_MINIMIZE);
                        break;
                    case CloseState::Maximized:
                        ::ShowWindow(windowHandle, SW_MAXIMIZE);
                        break;
                    case CloseState::FullScreen:
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
                        break;
                    case CloseState::CompactOverlay:
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay);
                        break;
                    case CloseState::BeforeActivation:
                    case CloseState::Restored:
                        break;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    if (setSize && state != CloseState::Restored)
                    {
                        window1->Width = requestedWidth;
                        window1->Height = requestedHeight;
                    }

                    if (state == CloseState::Restored)
                    {
                        // Close before the deferred restored-size capture runs.
                        window1->AppWindow->ResizeClient({ 580, 440 });
                    }

                    expectedWidth = window1->Width;
                    expectedHeight = window1->Height;
                    if (setSize && (state == CloseState::BeforeActivation ||
                        state == CloseState::FullScreen || state == CloseState::CompactOverlay))
                    {
                        VERIFY_ARE_EQUAL(requestedWidth, expectedWidth);
                        VERIFY_ARE_EQUAL(requestedHeight, expectedHeight);
                    }
                    if (state == CloseState::Restored)
                    {
                        VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Width), expectedWidth);
                        VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), expectedHeight);
                    }

                    sizeChangedRegistration.Attach(window1.get(),
                        ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                            [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^) { ++sizeChangedCount; }));
                    window1->Close();
                    sizeChangedCountAtClose = sizeChangedCount;

                    VERIFY_IS_FALSE(!!::IsWindow(windowHandle));
                    VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(expectedHeight, window1->Height);

                    window1->Width = 800.0;
                    expectedWidth = 800.0;
                    VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                    window1->Height = 600.0;
                    expectedHeight = 600.0;
                    VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                    window1->Close();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                    VERIFY_ARE_EQUAL(sizeChangedCountAtClose, sizeChangedCount);
                    Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                    VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                    HWND closedHandle = windowHandle;
                    VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&closedHandle));
                    VERIFY_IS_NULL(closedHandle);
                    VERIFY_THROWS_SPECIFIC_WINRT((void)window1->Bounds, Platform::Exception^,
                        [](Platform::Exception^ ex) { return ex->HResult == HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION); });
                });
            }
        }
    }

    void WindowIntegrationTests::WindowWidthHeightAfterCloseValidatesArguments()
    {
        TestCleanupWrapper cleanup;

        for (const bool setWidth : { false, true })
        {
            for (const bool largePendingRequest : { false, true })
            {
                WindowAutoCloser window1;
                double expectedWidth = 0.0;
                double expectedHeight = 0.0;
                bool closed = false;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    // Pending requests retain their exact value, even beyond the native size limit.
                    const double requestedSize = largePendingRequest ? (std::numeric_limits<double>::max)() :
                        (setWidth ? 601.123456789 : 401.987654321);
                    if (setWidth)
                    {
                        VERIFY_NO_THROW(window1->Width = requestedSize);
                    }
                    else
                    {
                        VERIFY_NO_THROW(window1->Height = requestedSize);
                    }
                    VERIFY_ARE_EQUAL(requestedSize, setWidth ? window1->Width : window1->Height);
                    expectedWidth = window1->Width;
                    expectedHeight = window1->Height;
                    window1->Close();
                    closed = true;
                    VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                    VERIFY_ARE_EQUAL(expectedHeight, window1->Height);

                    window1->MinWidth = 1.0;
                    window1->MaxHeight = 2.0;

                    const double invalidValues[] = { -1.0, std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() };
                    for (const double value : invalidValues)
                    {
                        VERIFY_THROWS_SPECIFIC_WINRT(window1->Width = value, Platform::Exception^,
                            [](Platform::Exception^ ex) { return ex->HResult == E_INVALIDARG; });
                        VERIFY_THROWS_SPECIFIC_WINRT(window1->Height = value, Platform::Exception^,
                            [](Platform::Exception^ ex) { return ex->HResult == E_INVALIDARG; });
                        VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                        VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                    }

                    VERIFY_THROWS_SPECIFIC_WINRT(window1->MinWidth = -1.0, Platform::Exception^,
                        [](Platform::Exception^ ex) { return ex->HResult == E_INVALIDARG; });
                    VERIFY_THROWS_SPECIFIC_WINRT(window1->MinHeight = std::numeric_limits<double>::infinity(), Platform::Exception^,
                        [](Platform::Exception^ ex) { return ex->HResult == E_INVALIDARG; });
                    VERIFY_THROWS_SPECIFIC_WINRT(window1->MaxWidth = -1.0, Platform::Exception^,
                        [](Platform::Exception^ ex) { return ex->HResult == E_INVALIDARG; });
                    VERIFY_THROWS_SPECIFIC_WINRT(window1->MaxHeight = std::numeric_limits<double>::quiet_NaN(), Platform::Exception^,
                        [](Platform::Exception^ ex) { return ex->HResult == E_INVALIDARG; });
                    VERIFY_ARE_EQUAL(1.0, window1->MinWidth);
                    VERIFY_ARE_EQUAL(0.0, window1->MinHeight);
                    VERIFY_IS_TRUE(std::isinf(window1->MaxWidth) && window1->MaxWidth > 0.0);
                    VERIFY_ARE_EQUAL(2.0, window1->MaxHeight);
                });

                if (!closed)
                {
                    continue;
                }

                for (const bool assignWidth : { false, true })
                {
                    for (const double value : { 0.0, 1.0e18, (std::numeric_limits<double>::max)() })
                    {
                        RunOnUIThread([&]()
                        {
                            LOG_OUTPUT(L"Post-close %s: value=%g, large pending request=%d",
                                assignWidth ? L"Width" : L"Height", value, largePendingRequest);
                            if (assignWidth)
                            {
                                VERIFY_NO_THROW(window1->Width = value);
                            }
                            else
                            {
                                VERIFY_NO_THROW(window1->Height = value);
                            }
                            if (assignWidth)
                            {
                                expectedWidth = value;
                            }
                            else
                            {
                                expectedHeight = value;
                            }
                            VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                            VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                        });
                    }
                }
            }
        }
    }

    void WindowIntegrationTests::WindowWidthHeightClosesDuringResize()
    {
        TestCleanupWrapper cleanup;
        const double requestedWidth = 601.123456789;
        const double requestedHeight = 401.987654321;

        for (const bool closeDuringActivation : { false, true })
        {
            WindowAutoCloser window1;
            auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
            bool closeRequested = false;
            double expectedWidth = 0.0;
            double expectedHeight = 0.0;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                if (!closeDuringActivation)
                {
                    window1->Activate();
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                sizeChangedRegistration.Attach(window1.get(),
                    ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                        [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^)
                        {
                            if (!closeRequested)
                            {
                                closeRequested = true;
                                expectedWidth = window1->Width;
                                expectedHeight = window1->Height;
                                if (closeDuringActivation)
                                {
                                    VERIFY_ARE_EQUAL(requestedWidth, expectedWidth);
                                    VERIFY_ARE_EQUAL(requestedHeight, expectedHeight);
                                }
                                window1->Close();
                            }
                        }));

                window1->Width = requestedWidth;
                if (closeDuringActivation)
                {
                    window1->Height = requestedHeight;
                    window1->Activate();
                }

                VERIFY_IS_TRUE(closeRequested);
                VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                VERIFY_THROWS_SPECIFIC_WINRT((void)window1->Bounds, Platform::Exception^,
                    [](Platform::Exception^ ex) { return ex->HResult == HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION); });
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
            });
        }
    }

    void WindowIntegrationTests::WindowWidthHeightSizeChangedReentrancy()
    {
        using Microsoft::UI::Windowing::AppWindowPresenterKind;

        TestCleanupWrapper cleanup;

        for (const bool toggleTitleBar : { false, true })
        {
            for (const bool switchPresenter : { false, true })
            {
                if (!toggleTitleBar && !switchPresenter)
                {
                    continue;
                }

                for (const bool setHeight : { false, true })
                {
                    WindowAutoCloser window1;
                    auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
                    bool handledResize = false;
                    wf::Size expectedRestoredSize{};
                    HWND windowHandle = nullptr;

                    RunOnUIThread([&]()
                    {
                        window1.Attach(ref new xaml::Window());
                        window1->Content = ref new xaml_controls::Grid();
                        window1->Width = 500.0;
                        if (setHeight)
                        {
                            window1->Height = 320.0;
                        }
                        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
                        window1->Activate();
                    });
                    TestServices::WindowHelper->WaitForIdle();

                    RunOnUIThread([&]()
                    {
                        sizeChangedRegistration.Attach(window1.get(),
                            ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                                [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^)
                                {
                                    if (handledResize)
                                    {
                                        return;
                                    }
                                    handledResize = true;
                                    if (toggleTitleBar)
                                    {
                                        window1->ExtendsContentIntoTitleBar = true;
                                    }
                                    const auto bounds = window1->Bounds;
                                    expectedRestoredSize = wf::Size{ bounds.Width, bounds.Height };
                                    if (switchPresenter)
                                    {
                                        window1->AppWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
                                    }
                                }));

                        window1->Width = 620.0;
                        VERIFY_IS_TRUE(handledResize);
                        if (switchPresenter)
                        {
                            VERIFY_ARE_EQUAL(AppWindowPresenterKind::FullScreen, window1->AppWindow->Presenter->Kind);
                        }
                        VERIFY_IS_TRUE(std::abs(window1->Width - expectedRestoredSize.Width) <= 2.0);
                        VERIFY_IS_TRUE(std::abs(window1->Height - expectedRestoredSize.Height) <= 2.0);

                        if (switchPresenter)
                        {
                            window1->AppWindow->SetPresenter(AppWindowPresenterKind::Default);
                        }
                        else
                        {
                            // The restore-size getter uses the tracked chrome while maximized.
                            ::ShowWindow(windowHandle, SW_MAXIMIZE);
                            VERIFY_IS_TRUE(std::abs(window1->Width - expectedRestoredSize.Width) <= 2.0);
                            VERIFY_IS_TRUE(std::abs(window1->Height - expectedRestoredSize.Height) <= 2.0);
                            ::ShowWindow(windowHandle, SW_RESTORE);
                        }
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
            }
        }
    }

    void WindowIntegrationTests::WindowWidthHeightAfterCloseChecksThread()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;
        DWORD owningThreadId = 0;

        RunOnUIThread([&]()
        {
            owningThreadId = ::GetCurrentThreadId();
            window1.Attach(ref new xaml::Window());
            window1->Width = 600.0;
            window1->Height = 400.0;
            window1->MinWidth = 300.0;
            window1->MaxHeight = 800.0;
        });

        for (const bool close : { false, true })
        {
            if (close)
            {
                RunOnUIThread([&]() { window1->Close(); });
            }

            VERIFY_ARE_NOT_EQUAL(owningThreadId, ::GetCurrentThreadId());
            VERIFY_THROWS_SPECIFIC_WINRT((void)window1->Width, Platform::Exception^,
                [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
            VERIFY_THROWS_SPECIFIC_WINRT((void)window1->Height, Platform::Exception^,
                [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
            VERIFY_THROWS_SPECIFIC_WINRT((void)window1->MinWidth, Platform::Exception^,
                [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
            VERIFY_THROWS_SPECIFIC_WINRT(window1->MaxHeight = 500.0, Platform::Exception^,
                [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
            for (const double value : { 800.0, -1.0 })
            {
                VERIFY_THROWS_SPECIFIC_WINRT(window1->Width = value, Platform::Exception^,
                    [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
                VERIFY_THROWS_SPECIFIC_WINRT(window1->Height = value, Platform::Exception^,
                    [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
            }

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(600.0, window1->Width);
                VERIFY_ARE_EQUAL(400.0, window1->Height);
                VERIFY_ARE_EQUAL(300.0, window1->MinWidth);
                VERIFY_ARE_EQUAL(800.0, window1->MaxHeight);
            });
        }
    }

    void WindowIntegrationTests::WindowWidthHeightDuringClose()
    {
        TestCleanupWrapper cleanup;

        for (const bool activate : { false, true })
        {
            LOG_OUTPUT(L"Close-handler sizing after activation=%d", activate);
            WindowAutoCloser window1;
            auto closedRegistration = CreateSafeEventRegistration(xaml::Window, Closed);
            auto finalClosedRegistration = CreateSafeEventRegistration(xaml::Window, Closed);
            bool cancelClose = true;
            int closedCount = 0;
            double expectedWidth = 0.0;
            double expectedHeight = 0.0;
            const double handlerHeight = 401.987654321;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->Width = 400.0;
                window1->Height = 300.0;
                window1->MinWidth = 300.0;
                window1->MaxWidth = 900.0;
                if (activate)
                {
                    window1->Activate();
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                closedRegistration.Attach(window1.get(),
                    ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                        [&](Platform::Object^, xaml::WindowEventArgs^ args)
                        {
                            ++closedCount;
                            window1->MinHeight = cancelClose ? 250.0 : 260.0;
                            VERIFY_IS_TRUE(std::abs(400.0 - window1->Width) <= 2.0);
                            VERIFY_IS_TRUE(std::abs(300.0 - window1->Height) <= 2.0);
                            window1->Width = 600.123456789;
                            if (activate)
                            {
                                VERIFY_IS_TRUE(std::abs(600.123456789 - window1->Bounds.Width) <= 2.0);
                            }
                            else
                            {
                                VERIFY_ARE_EQUAL(600.123456789, window1->Width);
                            }
                            // Reentrant Close must not freeze values before the remaining handlers.
                            window1->Close();
                            args->Handled = cancelClose;
                        }));
                finalClosedRegistration.Attach(window1.get(),
                    ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                        [&](Platform::Object^, xaml::WindowEventArgs^)
                        {
                            window1->Height = handlerHeight;
                            if (activate)
                            {
                                VERIFY_IS_TRUE(std::abs(handlerHeight - window1->Bounds.Height) <= 2.0);
                                // Close must capture this final native resize before its deferred tracking runs.
                                window1->AppWindow->ResizeClient({ 620, 460 });
                                expectedWidth = window1->Bounds.Width;
                                expectedHeight = window1->Bounds.Height;
                            }
                            else
                            {
                                expectedWidth = window1->Width;
                                expectedHeight = window1->Height;
                                VERIFY_ARE_EQUAL(handlerHeight, expectedHeight);
                            }
                        }));

                window1->Close();
                VERIFY_ARE_EQUAL(1, closedCount);
                VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                VERIFY_IS_TRUE(window1->Bounds.Width > 0);
                VERIFY_ARE_EQUAL(250.0, window1->MinHeight);
                window1->MaxHeight = 800.0;
                VERIFY_ARE_EQUAL(800.0, window1->MaxHeight);

                window1->Width = 400.0;
                window1->Height = 300.0;
                VERIFY_IS_TRUE(std::abs(400.0 - window1->Width) <= 2.0);
                VERIFY_IS_TRUE(std::abs(300.0 - window1->Height) <= 2.0);
                if (activate)
                {
                    VERIFY_IS_TRUE(std::abs(400.0 - window1->Bounds.Width) <= 2.0);
                    VERIFY_IS_TRUE(std::abs(300.0 - window1->Bounds.Height) <= 2.0);
                }
                cancelClose = false;
                window1->Close();
                VERIFY_ARE_EQUAL(2, closedCount);
                VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                VERIFY_ARE_EQUAL(300.0, window1->MinWidth);
                VERIFY_ARE_EQUAL(260.0, window1->MinHeight);
                VERIFY_ARE_EQUAL(900.0, window1->MaxWidth);
                VERIFY_ARE_EQUAL(800.0, window1->MaxHeight);
                window1->Width = 800.0;
                window1->Height = 600.0;
                expectedWidth = 800.0;
                expectedHeight = 600.0;
                VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                window1->MinWidth = 1.0;
                window1->MinHeight = 0.0;
                window1->MaxWidth = std::numeric_limits<double>::infinity();
                window1->MaxHeight = 2.0;
                VERIFY_ARE_EQUAL(1.0, window1->MinWidth);
                VERIFY_ARE_EQUAL(0.0, window1->MinHeight);
                VERIFY_IS_TRUE(std::isinf(window1->MaxWidth) && window1->MaxWidth > 0.0);
                VERIFY_ARE_EQUAL(2.0, window1->MaxHeight);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(expectedWidth, window1->Width);
                VERIFY_ARE_EQUAL(expectedHeight, window1->Height);
                VERIFY_ARE_EQUAL(1.0, window1->MinWidth);
                VERIFY_ARE_EQUAL(0.0, window1->MinHeight);
                VERIFY_IS_TRUE(std::isinf(window1->MaxWidth) && window1->MaxWidth > 0.0);
                VERIFY_ARE_EQUAL(2.0, window1->MaxHeight);
            });
        }
    }

    void WindowIntegrationTests::WindowWidthHeightRejectsBindingInMarkup()
    {
        TestCleanupWrapper cleanup;

        // A Window has no DataContext and isn't in a tree, so a classic {Binding} on Width/Height can
        // never resolve. Rather than silently pushing the binding's default (0) and collapsing the
        // window, the parser should fail the load with a helpful, property-named error.
        const wchar_t* expectedPhrase = L"Bindings are not permitted";

        auto verifyBindingRejected = [&](const wchar_t* axis, const wchar_t* markup)
        {
            bool threw = false;
            RunOnUIThread([&]()
            {
                try
                {
                    auto window = safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                        ref new Platform::String(markup)));
                    // If we somehow didn't throw, close the window so we don't leak it.
                    if (window) { window->Close(); }
                }
                catch (Platform::Exception^ ex)
                {
                    threw = true;
                    Platform::String^ message = ex->Message;
                    LOG_OUTPUT(L"%s binding load threw: hr=0x%08x message=\"%s\"",
                        axis, ex->HResult, message ? message->Data() : L"(null)");
                    VERIFY_IS_TRUE(message != nullptr && wcsstr(message->Data(), expectedPhrase) != nullptr,
                        L"Error message should explain that bindings aren't permitted on the property");
                }
            });
            VERIFY_IS_TRUE(threw, L"A classic {Binding} on Window.Width/Height should fail to parse");
        };

        verifyBindingRejected(L"Width",
            L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
            L"  Width='{Binding NonExistentProp}'>"
            L"  <StackPanel x:Name='rootPanel'/>"
            L"</Window>");

        verifyBindingRejected(L"Height",
            L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
            L"  Height='{Binding NonExistentProp}'>"
            L"  <StackPanel x:Name='rootPanel'/>"
            L"</Window>");
    }

    void WindowIntegrationTests::SetWindowWidthHeightWhileMinimizedUpdatesRestoreSize()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        const double initialWidth = 400.0;
        const double initialHeight = 300.0;
        const double restoreWidth = 640.0;
        const double restoreHeight = 480.0;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^> (xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Establish a known normal-state size to start from.
        RunOnUIThread([&]()
        {
            window1->Width = initialWidth;
            window1->Height = initialHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(__uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_IS_NOT_NULL(windowNative);
            HWND windowHandle = nullptr;
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();
            VERIFY_IS_TRUE(windowHandle != nullptr);

            // Minimize, then set Width/Height while minimized. Per WPF parity this must update
            // the *restore* size and leave the window minimized - it must not resize the live
            // (minimized) window.
            ::ShowWindow(windowHandle, SW_MINIMIZE);
            VERIFY_IS_TRUE(!!::IsIconic(windowHandle), L"Window should be minimized");

            LOG_OUTPUT(L"Setting Window->Width=%f, Window->Height=%f while minimized", restoreWidth, restoreHeight);
            window1->Width = restoreWidth;
            window1->Height = restoreHeight;

            VERIFY_IS_TRUE(!!::IsIconic(windowHandle), L"Window should still be minimized after setting Width/Height");

            // Getter should return the restore size while still minimized.
            const double wWhileMin = window1->Width;
            const double hWhileMin = window1->Height;
            LOG_OUTPUT(L"Getter while minimized: Width=%f, Height=%f", wWhileMin, hWhileMin);
            VERIFY_ARE_EQUAL(std::lround(restoreWidth), std::lround(wWhileMin), L"Width getter should return restore width while minimized");
            VERIFY_ARE_EQUAL(std::lround(restoreHeight), std::lround(hWhileMin), L"Height getter should return restore height while minimized");

            // Restore: the window should come back at the size we set while minimized.
            ::ShowWindow(windowHandle, SW_RESTORE);
            VERIFY_IS_FALSE(!!::IsIconic(windowHandle), L"Window should be restored");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double actualWidth = window1->Width;
            const double actualHeight = window1->Height;
            const auto bounds = window1->Bounds;
            LOG_OUTPUT(L"After restore: Width=%f, Height=%f, Bounds=(%f, %f, %f, %f)", actualWidth, actualHeight, bounds.X, bounds.Y, bounds.Width, bounds.Height);

            // The restored client size must match what we set while minimized, not the
            // pre-minimize size.
            VERIFY_ARE_EQUAL(std::lround(restoreWidth), std::lround(actualWidth));
            VERIFY_ARE_EQUAL(std::lround(restoreHeight), std::lround(actualHeight));
        });
    }

    void WindowIntegrationTests::CanGetSetWindowWidthHeightBothChromeModes()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;


        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        HWND windowHandle = nullptr;
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();
        });

        // --- Mode 1: ExtendsContentIntoTitleBar OFF (standard Win32 title bar) ---
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"--- ECITB OFF (standard title bar) ---");
            window1->ExtendsContentIntoTitleBar = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window1->Width = 800.0;
            window1->Height = 600.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"ECITB off: set 800x600, read back %fx%f", w, h);
            VERIFY_ARE_EQUAL(std::lround(800.0), std::lround(w));
            VERIFY_ARE_EQUAL(std::lround(600.0), std::lround(h));
        });

        // --- Mode 2: ExtendsContentIntoTitleBar ON (custom title bar) ---
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"--- ECITB ON (custom title bar) ---");
            window1->ExtendsContentIntoTitleBar = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LogWindowGeometry(L"ECITB on before setting 700x500", windowHandle, window1.get());
        });

        RunOnUIThread([&]()
        {
            window1->Width = 700.0;
            window1->Height = 500.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"ECITB on: set 700x500, read back %fx%f", w, h);
            LogWindowGeometry(L"ECITB on after setting 700x500", windowHandle, window1.get());
            VERIFY_ARE_EQUAL(std::lround(700.0), std::lround(w));
            VERIFY_ARE_EQUAL(std::lround(500.0), std::lround(h));
        });

        // --- Mode 2b: ECITB ON with a Tall title bar ---
        // AppWindowTitleBar.PreferredHeightOption only takes effect with ECITB on, and it changes
        // layout *within* the client area, not the Win32 window/client boundary. So the measured
        // chrome is unchanged and Width/Height must still round-trip. (Verified separately: Tall
        // moves the window/client split by 0px.)
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"--- ECITB ON + Tall title bar ---");
            window1->AppWindow->TitleBar->PreferredHeightOption = Microsoft::UI::Windowing::TitleBarHeightOption::Tall;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window1->Width = 720.0;
            window1->Height = 520.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"ECITB on + Tall: set 720x520, read back %fx%f (Bounds=%fx%f)", w, h, window1->Bounds.Width, window1->Bounds.Height);
            VERIFY_ARE_EQUAL(std::lround(720.0), std::lround(w));
            VERIFY_ARE_EQUAL(std::lround(520.0), std::lround(h));
        });

        // Reset the title bar height back to Standard before toggling ECITB off.
        RunOnUIThread([&]()
        {
            window1->AppWindow->TitleBar->PreferredHeightOption = Microsoft::UI::Windowing::TitleBarHeightOption::Standard;
        });
        TestServices::WindowHelper->WaitForIdle();

        // --- Mode 3: Toggle back to ECITB OFF to confirm it still works ---
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"--- ECITB OFF again ---");
            window1->ExtendsContentIntoTitleBar = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window1->Width = 640.0;
            window1->Height = 480.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"ECITB off (again): set 640x480, read back %fx%f", w, h);
            VERIFY_ARE_EQUAL(std::lround(640.0), std::lround(w));
            VERIFY_ARE_EQUAL(std::lround(480.0), std::lround(h));
        });
    }

    void WindowIntegrationTests::SetWindowWidthWhileMaximizedUpdatesRestoreSize()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        const double initialWidth = 500.0;
        const double initialHeight = 400.0;
        const double newRestoreWidth = 900.0;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Get the HWND once for maximize/restore via ShowWindow.
        HWND windowHandle = nullptr;
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();
        });

        // Test both chrome modes: the caption height changes how the client area
        // is computed, so we want to make sure both paths work.
        bool ecitbModes[] = { false, true };
        for (int modeIndex = 0; modeIndex < 2; modeIndex++)
        {
            bool ecitb = ecitbModes[modeIndex];
            LOG_OUTPUT(L"=== ExtendsContentIntoTitleBar = %s ===", ecitb ? L"true" : L"false");

            RunOnUIThread([&]()
            {
                window1->ExtendsContentIntoTitleBar = ecitb;
            });
            TestServices::WindowHelper->WaitForIdle();

            // Set a known normal-state size.
            RunOnUIThread([&]()
            {
                window1->Width = initialWidth;
                window1->Height = initialHeight;
            });
            TestServices::WindowHelper->WaitForIdle();

            // Maximize, set only Width, then restore.
            RunOnUIThread([&]()
            {
                ::ShowWindow(windowHandle, SW_MAXIMIZE);
                VERIFY_IS_TRUE(!!::IsZoomed(windowHandle), L"Window should be maximized");

                LOG_OUTPUT(L"Setting Width=%f while maximized (Height unchanged)", newRestoreWidth);
                window1->Width = newRestoreWidth;

                VERIFY_IS_TRUE(!!::IsZoomed(windowHandle), L"Window should still be maximized after setting Width");

                // Getter should reflect the new restore size while still maximized.
                const double wWhileMax = window1->Width;
                const double hWhileMax = window1->Height;
                LOG_OUTPUT(L"Getter while maximized: Width=%f, Height=%f", wWhileMax, hWhileMax);
                VERIFY_ARE_EQUAL(std::lround(newRestoreWidth), std::lround(wWhileMax), L"Width getter should return new restore width while maximized");
                VERIFY_ARE_EQUAL(std::lround(initialHeight), std::lround(hWhileMax), L"Height getter should return original restore height (not clobbered)");

                ::ShowWindow(windowHandle, SW_RESTORE);
                VERIFY_IS_FALSE(!!::IsZoomed(windowHandle), L"Window should be restored");
            });
            TestServices::WindowHelper->WaitForIdle();

            // Verify the restore size: Width should be newRestoreWidth, Height should
            // be the original initialHeight (not clobbered by the maximized live height).
            RunOnUIThread([&]()
            {
                const double w = window1->Width;
                const double h = window1->Height;
                LOG_OUTPUT(L"After restore: Width=%f, Height=%f", w, h);

                VERIFY_ARE_EQUAL(std::lround(newRestoreWidth), std::lround(w));
                VERIFY_ARE_EQUAL(std::lround(initialHeight), std::lround(h));
            });
        }
    }

    void WindowIntegrationTests::SetWindowWidthHeightWhileMaximizedWithECITBPreservesOuterClientOffset()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        const double initialWidth = 500.0;
        const double initialHeight = 400.0;
        const double restoreWidth = 720.0;
        const double restoreHeight = 560.0;
        const double tolerance = 2.0;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        HWND windowHandle = nullptr;
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();
        });

        auto captureOuterClientOffset = [&](double& widthOffset, double& heightOffset)
        {
            RECT outerRect{};
            VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerRect));

            const UINT dpi = ::GetDpiForWindow(windowHandle);
            const double scale = static_cast<double>(dpi) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
            const double outerWidthInDips = static_cast<double>(outerRect.right - outerRect.left) / scale;
            const double outerHeightInDips = static_cast<double>(outerRect.bottom - outerRect.top) / scale;

            widthOffset = outerWidthInDips - window1->Width;
            heightOffset = outerHeightInDips - window1->Height;
            LogWindowGeometry(L"ECITB restore-size offset capture", windowHandle, window1.get());
        };

        double initialWidthOffset = 0.0;
        double initialHeightOffset = 0.0;
        RunOnUIThread([&]()
        {
            window1->ExtendsContentIntoTitleBar = true;
            window1->Width = initialWidth;
            window1->Height = initialHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            captureOuterClientOffset(initialWidthOffset, initialHeightOffset);
        });

        RunOnUIThread([&]()
        {
            ::ShowWindow(windowHandle, SW_MAXIMIZE);
            VERIFY_IS_TRUE(!!::IsZoomed(windowHandle), L"Window should be maximized");

            window1->Width = restoreWidth;
            window1->Height = restoreHeight;

            VERIFY_IS_TRUE(!!::IsZoomed(windowHandle), L"Window should still be maximized after setting Width/Height");
            VERIFY_ARE_EQUAL(std::lround(restoreWidth), std::lround(window1->Width), L"Getter should return restore width while maximized");
            VERIFY_ARE_EQUAL(std::lround(restoreHeight), std::lround(window1->Height), L"Getter should return restore height while maximized");

            ::ShowWindow(windowHandle, SW_RESTORE);
            VERIFY_IS_FALSE(!!::IsZoomed(windowHandle), L"Window should be restored");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::lround(restoreWidth), std::lround(window1->Width));
            VERIFY_ARE_EQUAL(std::lround(restoreHeight), std::lround(window1->Height));

            double restoredWidthOffset = 0.0;
            double restoredHeightOffset = 0.0;
            captureOuterClientOffset(restoredWidthOffset, restoredHeightOffset);

            VERIFY_IS_TRUE(std::abs(initialWidthOffset - restoredWidthOffset) <= tolerance,
                L"Restored HWND outer width should have the same chrome offset from Window.Width as before maximize");
            VERIFY_IS_TRUE(std::abs(initialHeightOffset - restoredHeightOffset) <= tolerance,
                L"Restored HWND outer height should have the same chrome offset from Window.Height as before maximize");
        });
    }

    void WindowIntegrationTests::GetWindowWidthHeightWhileMaximizedReportsRestoreSize()
    {
        TestCleanupWrapper cleanup;

        // While maximized the getter returns the *restore* size (what the window un-maximizes to),
        // never the live maximized size. This holds whether or not the app ever set Width/Height,
        // because the OS tracks the restore rect in WINDOWPLACEMENT - the deliberate contrast to
        // FullScreen/CompactOverlay, where there is no OS-tracked restore size. This walks both:
        //   Phase 1: never set - the getter returns the OS-tracked normal restore size.
        //   Phase 2: set a value, then set again while maximized - the getter tracks the restore size.
        const double setRestoreWidth = 500.0;
        const double setRestoreHeight = 400.0;
        const double setWhileMaxWidth = 640.0;
        const double setWhileMaxHeight = 480.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        WindowAutoCloser window1;
        HWND windowHandle = nullptr;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // ---- Phase 1: never set Width/Height. ----
        double normalWidth = 0, normalHeight = 0;
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();

            normalWidth = window1->Width;
            normalHeight = window1->Height;
            LOG_OUTPUT(L"Normal (never set): Width=%f, Height=%f", normalWidth, normalHeight);
        });

        RunOnUIThread([&]() { ::ShowWindow(windowHandle, SW_MAXIMIZE); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double maxBoundsW = window1->Bounds.Width;
            const double maxBoundsH = window1->Bounds.Height;
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"Maximized (never set): Bounds=%fx%f Width/Height=%fx%f (normal was %fx%f)", maxBoundsW, maxBoundsH, w, h, normalWidth, normalHeight);

            VERIFY_IS_TRUE(areClose(normalWidth, w), L"Maximized getter should return the restore width even when never set");
            VERIFY_IS_TRUE(areClose(normalHeight, h), L"Maximized getter should return the restore height even when never set");

            // Sanity: the live maximized window is larger than the restore size, so the checks above
            // aren't vacuous and the getter clearly isn't returning the live maximized size.
            VERIFY_IS_TRUE(maxBoundsW > normalWidth + tolerance || maxBoundsH > normalHeight + tolerance,
                L"Maximized live Bounds should be larger than the restore size");
            VERIFY_IS_FALSE(areClose(maxBoundsW, w) && areClose(maxBoundsH, h),
                L"Maximized getter should not return the live maximized size");
        });

        RunOnUIThread([&]() { ::ShowWindow(windowHandle, SW_RESTORE); });
        TestServices::WindowHelper->WaitForIdle();

        // ---- Phase 2: set a value, maximize, then set again while maximized. ----
        RunOnUIThread([&]()
        {
            window1->Width = setRestoreWidth;
            window1->Height = setRestoreHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { ::ShowWindow(windowHandle, SW_MAXIMIZE); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"Maximized (after set): Width=%f, Height=%f", w, h);
            VERIFY_IS_TRUE(areClose(setRestoreWidth, w), L"Getter should return the set restore width while maximized");
            VERIFY_IS_TRUE(areClose(setRestoreHeight, h), L"Getter should return the set restore height while maximized");

            // Setting while maximized updates the restore size only; the live window stays maximized.
            window1->Width = setWhileMaxWidth;
            window1->Height = setWhileMaxHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"Maximized (after set-while-maximized): Width=%f, Height=%f", w, h);
            VERIFY_IS_TRUE(areClose(setWhileMaxWidth, w), L"Getter should return the restore width we just set while maximized");
            VERIFY_IS_TRUE(areClose(setWhileMaxHeight, h), L"Getter should return the restore height we just set while maximized");

            ::ShowWindow(windowHandle, SW_RESTORE);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // After restore, the window comes back at the size we set while maximized.
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"After restore: Width=%f, Height=%f", w, h);
            VERIFY_IS_TRUE(areClose(setWhileMaxWidth, w), L"After restore, width should be the size set while maximized");
            VERIFY_IS_TRUE(areClose(setWhileMaxHeight, h), L"After restore, height should be the size set while maximized");
        });
    }

    void WindowIntegrationTests::GetWindowWidthHeightAfterSettingWhileMaximizedThenFullScreenReportsSetSize()
    {
        TestCleanupWrapper cleanup;

        // Regression: set Width/Height while maximized, then switch straight into FullScreen (a
        // non-sizing presenter) without un-maximizing first. FullScreen's getter reads the tracked
        // restored size (m_lastRestoredClientSizeDips), so setting while maximized must keep that in
        // sync - otherwise the getter reports the previously tracked size instead of the value just set.
        const double initialWidth = 500.0;
        const double initialHeight = 400.0;
        const double setWhileMaxWidth = 720.0;
        const double setWhileMaxHeight = 560.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        WindowAutoCloser window1;
        HWND windowHandle = nullptr;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Establish a known restored size, then capture the HWND.
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();

            window1->Width = initialWidth;
            window1->Height = initialHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Maximize, then set a new size while maximized (updates the restore size only).
        RunOnUIThread([&]() { ::ShowWindow(windowHandle, SW_MAXIMIZE); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsZoomed(windowHandle), L"Window should be maximized");
            window1->Width = setWhileMaxWidth;
            window1->Height = setWhileMaxHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Switch straight from maximized into FullScreen (no un-maximize in between).
        RunOnUIThread([&]()
        {
            window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"In FullScreen after set-while-maximized: Width=%f Height=%f (set was %fx%f)", w, h, setWhileMaxWidth, setWhileMaxHeight);
            VERIFY_IS_TRUE(areClose(setWhileMaxWidth, w), L"FullScreen getter should report the width set while maximized, not a stale tracked size");
            VERIFY_IS_TRUE(areClose(setWhileMaxHeight, h), L"FullScreen getter should report the height set while maximized, not a stale tracked size");
        });
    }

    void WindowIntegrationTests::SetWindowWidthHeightInNonDefaultPresenterIsDeferred()
    {
        TestCleanupWrapper cleanup;

        // Setting Width/Height while a non-sizing presenter (FullScreen/CompactOverlay) is active
        // no longer throws. The requested client size is remembered (and returned by the getter),
        // then applied when the window returns to the Default/Overlapped presenter - mirroring how
        // SetWindowPlacement remembers rcNormalPosition while maximized/minimized.
        const double originalWidth = 500.0;
        const double originalHeight = 400.0;
        const double deferredWidth = 900.0;
        const double deferredHeight = 700.0;

        auto runForPresenter = [&](Microsoft::UI::Windowing::AppWindowPresenterKind presenterKind, const wchar_t* presenterName)
        {
            LOG_OUTPUT(L"===== Presenter: %s =====", presenterName);

            WindowAutoCloser window1;
            wf::Rect liveBoundsInPresenter{};

            RunOnUIThread([&]()
            {
                window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L"  >"
                    L"  <StackPanel x:Name='rootPanel'/>"
                    L"</Window>")));
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            // Set a known normal-state size.
            RunOnUIThread([&]()
            {
                window1->Width = originalWidth;
                window1->Height = originalHeight;
            });
            TestServices::WindowHelper->WaitForIdle();

            // Enter the non-default presenter via AppWindow.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Entering %s via AppWindow.SetPresenter", presenterName);
                window1->AppWindow->SetPresenter(presenterKind);
            });
            TestServices::WindowHelper->WaitForIdle();

            // Capture the live (presenter) bounds so we can prove the deferred set below does not
            // resize the live window - e.g. yank a FullScreen window back to a restored rect.
            RunOnUIThread([&]()
            {
                liveBoundsInPresenter = window1->Bounds;
                LOG_OUTPUT(L"Live bounds in %s: %f x %f", presenterName, liveBoundsInPresenter.Width, liveBoundsInPresenter.Height);
            });

            // Setting Width/Height in a non-sizing presenter is remembered, not rejected, and the
            // getter returns the remembered value while that presenter is active.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Setting Width/Height in %s (should be remembered, not throw)", presenterName);
                window1->Width = deferredWidth;
                window1->Height = deferredHeight;

                LOG_OUTPUT(L"After set in %s: Width=%f, Height=%f", presenterName, window1->Width, window1->Height);
                VERIFY_ARE_EQUAL(std::lround(deferredWidth), std::lround(window1->Width), L"Width getter should return the remembered value in a non-sizing presenter");
                VERIFY_ARE_EQUAL(std::lround(deferredHeight), std::lround(window1->Height), L"Height getter should return the remembered value in a non-sizing presenter");

                // The remembered set must NOT touch the live window: it should still fill the
                // presenter (e.g. still be full-screen), not snap to the deferred/restore size.
                const auto liveBoundsAfterSet = window1->Bounds;
                LOG_OUTPUT(L"Live bounds after set in %s: %f x %f", presenterName, liveBoundsAfterSet.Width, liveBoundsAfterSet.Height);
                VERIFY_ARE_EQUAL(std::lround(liveBoundsInPresenter.Width), std::lround(liveBoundsAfterSet.Width), L"Setting Width in a non-sizing presenter must not resize the live window");
                VERIFY_ARE_EQUAL(std::lround(liveBoundsInPresenter.Height), std::lround(liveBoundsAfterSet.Height), L"Setting Height in a non-sizing presenter must not resize the live window");
            });
            TestServices::WindowHelper->WaitForIdle();

            // Return to the Default presenter; the remembered size should now be applied to the window.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Returning %s to the Default presenter", presenterName);
                window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"After returning to Default: Width=%f, Height=%f", window1->Width, window1->Height);
                VERIFY_ARE_EQUAL(std::lround(deferredWidth), std::lround(window1->Width), L"After returning to Default, width should be the remembered value");
                VERIFY_ARE_EQUAL(std::lround(deferredHeight), std::lround(window1->Height), L"After returning to Default, height should be the remembered value");
            });
        };

        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen, L"FullScreen");
        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay, L"CompactOverlay");
    }

    void WindowIntegrationTests::GetWindowWidthHeightInNonDefaultPresenterWithoutSetReturnsRestoreSize()
    {
        TestCleanupWrapper cleanup;

        // Per spec: in a non-default presenter (FullScreen/CompactOverlay) the getter returns the
        // restore size - the size the window had in its restored state - even if the app never set
        // Width/Height. (The opt-in only governs whether the runtime *resizes* the window, not what
        // the getter reports.) The window still round-trips through the presenter untouched, because
        // for a never-set app the runtime imposes no size on exit - the presenter restores it.
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        auto runForPresenter = [&](Microsoft::UI::Windowing::AppWindowPresenterKind presenterKind, const wchar_t* presenterName)
        {
            LOG_OUTPUT(L"===== Presenter: %s =====", presenterName);

            WindowAutoCloser window1;

            RunOnUIThread([&]()
            {
                window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L"  >"
                    L"  <StackPanel x:Name='rootPanel'/>"
                    L"</Window>")));
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            // Capture the restored-state size. We deliberately never set Width/Height anywhere.
            double normalBoundsW = 0, normalBoundsH = 0;
            RunOnUIThread([&]()
            {
                normalBoundsW = window1->Bounds.Width;
                normalBoundsH = window1->Bounds.Height;
                const double normalWidth = window1->Width;
                const double normalHeight = window1->Height;
                LOG_OUTPUT(L"Restored: Bounds=%fx%f Width/Height=%fx%f", normalBoundsW, normalBoundsH, normalWidth, normalHeight);

                // In the restored state, the getter equals Bounds (restore size == live size).
                VERIFY_IS_TRUE(areClose(normalBoundsW, normalWidth), L"Restored: Width should equal Bounds.Width");
                VERIFY_IS_TRUE(areClose(normalBoundsH, normalHeight), L"Restored: Height should equal Bounds.Height");
            });

            // Enter the non-default presenter.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Entering %s via AppWindow.SetPresenter", presenterName);
                window1->AppWindow->SetPresenter(presenterKind);
            });
            TestServices::WindowHelper->WaitForIdle();

            // Even though nothing was ever set, the getter reports the RESTORE size (the pre-presenter
            // restored size), NOT the live full-screen / compact size.
            RunOnUIThread([&]()
            {
                const double liveBoundsW = window1->Bounds.Width;
                const double liveBoundsH = window1->Bounds.Height;
                const double w = window1->Width;
                const double h = window1->Height;
                LOG_OUTPUT(L"%s: Bounds=%fx%f Width/Height=%fx%f (restore was %fx%f)", presenterName, liveBoundsW, liveBoundsH, w, h, normalBoundsW, normalBoundsH);

                VERIFY_IS_TRUE(areClose(normalBoundsW, w), L"Width should report the restore size in a non-default presenter even when never set");
                VERIFY_IS_TRUE(areClose(normalBoundsH, h), L"Height should report the restore size in a non-default presenter even when never set");

                // Sanity: the presenter actually changed the live size, so the getter is clearly
                // returning the restore size and not just the live size.
                VERIFY_IS_FALSE(areClose(liveBoundsW, normalBoundsW) && areClose(liveBoundsH, normalBoundsH),
                    L"Presenter should have changed the live size relative to the restore size");
                VERIFY_IS_FALSE(areClose(liveBoundsW, w) && areClose(liveBoundsH, h),
                    L"Getter should not be returning the live presenter size");
            });

            // Return to the Default presenter. Since we never set Width/Height, WinUI imposes nothing;
            // the window restores to its original size on its own (the presenter's own restore).
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Returning %s to the Default presenter", presenterName);
                window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                const double w = window1->Width;
                const double h = window1->Height;
                LOG_OUTPUT(L"After return to Default: Bounds=%fx%f Width/Height=%fx%f", window1->Bounds.Width, window1->Bounds.Height, w, h);

                VERIFY_IS_TRUE(areClose(normalBoundsW, w), L"After return, width should be back to the original restored size");
                VERIFY_IS_TRUE(areClose(normalBoundsH, h), L"After return, height should be back to the original restored size");
            });
        };

        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen, L"FullScreen");
        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay, L"CompactOverlay");
    }

    void WindowIntegrationTests::ToggleECITBPreservesSetClientSize()
    {
        TestCleanupWrapper cleanup;

        // Once Height has been set, toggling ExtendsContentIntoTitleBar (ECITB) preserves the
        // client size - the physical window shrinks/grows by the caption rather than the client area
        // changing. This covers two facets:
        //   Facet 1 (order independence): set-then-toggle and toggle-then-set end with the same
        //            client size, which is the value that was set.
        //   Facet 2 (round-trip): toggling ECITB on then off again keeps the set size at each step.
        const double targetWidth = 700.0;
        const double targetHeight = 500.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        auto measure = [&](bool toggleEcitbFirst, const wchar_t* label, double& outWidth, double& outHeight)
        {
            LOG_OUTPUT(L"===== %s =====", label);

            WindowAutoCloser window1;

            RunOnUIThread([&]()
            {
                window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L"  >"
                    L"  <StackPanel x:Name='rootPanel'/>"
                    L"</Window>")));
                window1->Activate();
                // Start from a known state: standard title bar (ECITB off).
                window1->ExtendsContentIntoTitleBar = false;
            });
            TestServices::WindowHelper->WaitForIdle();

            if (toggleEcitbFirst)
            {
                RunOnUIThread([&]() { window1->ExtendsContentIntoTitleBar = true; });
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    window1->Width = targetWidth;
                    window1->Height = targetHeight;
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            else
            {
                RunOnUIThread([&]()
                {
                    window1->Width = targetWidth;
                    window1->Height = targetHeight;
                });
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { window1->ExtendsContentIntoTitleBar = true; });
                TestServices::WindowHelper->WaitForIdle();
            }

            RunOnUIThread([&]()
            {
                outWidth = window1->Width;
                outHeight = window1->Height;
                LOG_OUTPUT(L"%s result: Width=%f, Height=%f (Bounds=%fx%f)", label, outWidth, outHeight, window1->Bounds.Width, window1->Bounds.Height);
            });
        };

        double widthA = 0, heightA = 0; // set, then toggle ECITB
        double widthB = 0, heightB = 0; // toggle ECITB, then set
        measure(false, L"Order A: set Height then toggle ECITB", widthA, heightA);
        measure(true, L"Order B: toggle ECITB then set Height", widthB, heightB);

        // Both orders should land on the same client size, and that size should be what we set.
        VERIFY_IS_TRUE(areClose(targetHeight, heightA), L"Order A: client Height should equal the value set, even though ECITB was toggled afterward");
        VERIFY_IS_TRUE(areClose(targetHeight, heightB), L"Order B: client Height should equal the value set");
        VERIFY_IS_TRUE(areClose(heightA, heightB), L"Client Height should be the same regardless of order");

        VERIFY_IS_TRUE(areClose(targetWidth, widthA), L"Order A: client Width should equal the value set");
        VERIFY_IS_TRUE(areClose(targetWidth, widthB), L"Order B: client Width should equal the value set");
        VERIFY_IS_TRUE(areClose(widthA, widthB), L"Client Width should be the same regardless of order");

        // --- Facet 2: round-trip - set with ECITB off, toggle on then off, size preserved each step. ---
        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
            window1->ExtendsContentIntoTitleBar = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window1->Width = targetWidth;
            window1->Height = targetHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"ECITB off, after set: Width=%f Height=%f", window1->Width, window1->Height);
            VERIFY_IS_TRUE(areClose(targetWidth, window1->Width), L"Width should be the set value (ECITB off)");
            VERIFY_IS_TRUE(areClose(targetHeight, window1->Height), L"Height should be the set value (ECITB off)");
        });

        // Toggle ECITB ON - client size should be preserved.
        RunOnUIThread([&]() { window1->ExtendsContentIntoTitleBar = true; });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"ECITB on: Width=%f Height=%f", window1->Width, window1->Height);
            VERIFY_IS_TRUE(areClose(targetWidth, window1->Width), L"Width should be preserved when toggling ECITB on");
            VERIFY_IS_TRUE(areClose(targetHeight, window1->Height), L"Height should be preserved when toggling ECITB on");
        });

        // Toggle ECITB OFF again - client size should still be preserved.
        RunOnUIThread([&]() { window1->ExtendsContentIntoTitleBar = false; });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"ECITB off again: Width=%f Height=%f", window1->Width, window1->Height);
            VERIFY_IS_TRUE(areClose(targetWidth, window1->Width), L"Width should be preserved when toggling ECITB back off");
            VERIFY_IS_TRUE(areClose(targetHeight, window1->Height), L"Height should be preserved when toggling ECITB back off");
        });
    }

    void WindowIntegrationTests::ToggleECITBWithoutSetLeavesWindowSizeUnchanged()
    {
        TestCleanupWrapper cleanup;

        // If the app never set Width/Height, toggling ExtendsContentIntoTitleBar
        // does NOT change the window size. The outer window rect stays put; only the client area
        // changes as the caption folds in/out. This is the compat guarantee for non-users, and it
        // guards the opt-in gate on the Height-aware ECITB resize.
        const double tolerance = 3.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        WindowAutoCloser window1;
        HWND windowHandle = nullptr;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();

            // Start from a known state: standard title bar (ECITB off). We never set Width/Height.
            window1->ExtendsContentIntoTitleBar = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Helper: read the outer window size and the client height in DIPs.
        auto readGeometryInDips = [&](double& outerW, double& outerH, double& clientH)
        {
            RECT outer{};
            VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outer));
            RECT client{};
            VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &client));
            const double scale = static_cast<double>(::GetDpiForWindow(windowHandle)) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
            outerW = (outer.right - outer.left) / scale;
            outerH = (outer.bottom - outer.top) / scale;
            clientH = (client.bottom - client.top) / scale;
        };

        double outerWBefore = 0, outerHBefore = 0, clientHBefore = 0;
        RunOnUIThread([&]()
        {
            readGeometryInDips(outerWBefore, outerHBefore, clientHBefore);
            LOG_OUTPUT(L"Before toggle: outer=%fx%f clientH=%f", outerWBefore, outerHBefore, clientHBefore);
        });

        RunOnUIThread([&]()
        {
            window1->ExtendsContentIntoTitleBar = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            double outerWAfter = 0, outerHAfter = 0, clientHAfter = 0;
            readGeometryInDips(outerWAfter, outerHAfter, clientHAfter);
            LOG_OUTPUT(L"After toggle: outer=%fx%f clientH=%f", outerWAfter, outerHAfter, clientHAfter);

            // The outer window rect must not change for an app that never set Width/Height.
            VERIFY_IS_TRUE(areClose(outerWBefore, outerWAfter), L"Outer window width should not change when toggling ECITB without setting Width/Height");
            VERIFY_IS_TRUE(areClose(outerHBefore, outerHAfter), L"Outer window height should not change when toggling ECITB without setting Width/Height");

            // Sanity: the toggle had an effect - the caption folded into the client area, so the
            // client height grew. (If this didn't change, the outer-unchanged check would be vacuous.)
            VERIFY_IS_TRUE(std::abs(clientHAfter - clientHBefore) > 5.0, L"Client height should change as the caption folds into the client area");
        });
    }

    void WindowIntegrationTests::ToggleECITBPreservesClientHeightOnlyAfterHeightSet()
    {
        TestCleanupWrapper cleanup;

        const double requestedHeight = 300.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        for (const bool setBeforeActivation : { false, true })
        {
            for (const bool setHeight : { false, true })
            {
                for (const bool setWidth : { false, true })
                {
                    LOG_OUTPUT(L"Before activation=%d, set Height=%d, set Width=%d",
                        setBeforeActivation, setHeight, setWidth);

                    WindowAutoCloser window1;
                    HWND windowHandle = nullptr;
                    auto setSize = [&]()
                    {
                        if (setHeight)
                        {
                            window1->Height = requestedHeight;
                        }
                        if (setWidth)
                        {
                            // A later Width assignment must not clear the Height opt-in.
                            window1->Width = 600.0;
                        }
                    };

                    RunOnUIThread([&]()
                    {
                        window1.Attach(ref new xaml::Window());
                        window1->Content = ref new xaml_controls::Grid();
                        window1->ExtendsContentIntoTitleBar = false;
                        if (setBeforeActivation)
                        {
                            setSize();
                        }

                        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
                        window1->Activate();
                    });
                    TestServices::WindowHelper->WaitForIdle();

                    RunOnUIThread([&]()
                    {
                        if (!setBeforeActivation)
                        {
                            setSize();
                        }

                        // Resize outside the properties so preservation must use the current height,
                        // not the last assigned Height value.
                        const double scale = static_cast<double>(::GetDpiForWindow(windowHandle)) / USER_DEFAULT_SCREEN_DPI;
                        window1->AppWindow->ResizeClient({
                            static_cast<int>(std::round(640.0 * scale)),
                            static_cast<int>(std::round(480.0 * scale)) });
                    });
                    TestServices::WindowHelper->WaitForIdle();

                    RunOnUIThread([&]()
                    {
                        VERIFY_IS_TRUE(areClose(480.0, window1->Height), L"The native resize should replace the assigned client height");
                    });

                    for (const bool extend : { true, false })
                    {
                        RECT outerBefore{};
                        wf::Rect boundsBefore{};
                        RunOnUIThread([&]()
                        {
                            VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerBefore));
                            boundsBefore = window1->Bounds;
                            LogWindowGeometry(L"Before title-bar toggle", windowHandle, window1.get());
                            window1->ExtendsContentIntoTitleBar = extend;
                        });
                        TestServices::WindowHelper->WaitForIdle();

                        RunOnUIThread([&]()
                        {
                            RECT outerAfter{};
                            VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerAfter));
                            const auto boundsAfter = window1->Bounds;
                            const LONG outerHeightBefore = outerBefore.bottom - outerBefore.top;
                            const LONG outerHeightAfter = outerAfter.bottom - outerAfter.top;
                            LogWindowGeometry(L"After title-bar toggle", windowHandle, window1.get());

                            VERIFY_ARE_EQUAL(outerBefore.right - outerBefore.left, outerAfter.right - outerAfter.left);
                            VERIFY_IS_TRUE(areClose(boundsBefore.Width, boundsAfter.Width), L"Client width should not change");
                            VERIFY_IS_TRUE(areClose(boundsAfter.Height, window1->Height), L"Height should reflect the current client height");
                            if (setHeight)
                            {
                                VERIFY_IS_TRUE(areClose(boundsBefore.Height, boundsAfter.Height),
                                    L"Setting Height should preserve the current client height, even after a native resize");
                                VERIFY_IS_TRUE(extend ? outerHeightAfter < outerHeightBefore : outerHeightAfter > outerHeightBefore,
                                    L"The outer height should change to preserve client height");
                            }
                            else
                            {
                                VERIFY_ARE_EQUAL(outerHeightBefore, outerHeightAfter,
                                    L"Setting only Width must not enable client-height preservation");
                                VERIFY_IS_TRUE(extend ? boundsAfter.Height > boundsBefore.Height + 5.0 :
                                    boundsAfter.Height < boundsBefore.Height - 5.0,
                                    L"Client height should change as the title bar enters or leaves the client area");
                            }
                        });
                    }
                }
            }
        }
    }

    void WindowIntegrationTests::ToggleECITBInNonRestoredStateDoesNotPreserveClientHeight()
    {
        TestCleanupWrapper cleanup;
        enum class WindowState { Minimized, Maximized, FullScreen, CompactOverlay };
        const WindowState states[] = { WindowState::Minimized, WindowState::Maximized,
            WindowState::FullScreen, WindowState::CompactOverlay };

        for (const auto state : states)
        {
            for (const bool extend : { false, true })
            {
                LOG_OUTPUT(L"Title-bar toggle in state=%d, extend=%d", static_cast<int>(state), extend);
                WindowAutoCloser window1;
                HWND windowHandle = nullptr;
                RECT restoredOuter{};
                double restoredClientHeight = 0.0;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    window1->Content = ref new xaml_controls::Grid();
                    window1->ExtendsContentIntoTitleBar = !extend;
                    window1->Width = 500.0;
                    window1->Height = 300.0;
                    Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                    VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                    VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
                    window1->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &restoredOuter));
                    restoredClientHeight = window1->Bounds.Height;
                    switch (state)
                    {
                    case WindowState::Minimized:
                        ::ShowWindow(windowHandle, SW_MINIMIZE);
                        break;
                    case WindowState::Maximized:
                        ::ShowWindow(windowHandle, SW_MAXIMIZE);
                        break;
                    case WindowState::FullScreen:
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
                        break;
                    case WindowState::CompactOverlay:
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay);
                        break;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    const auto presenterBefore = window1->AppWindow->Presenter->Kind;
                    const bool minimizedBefore = !!::IsIconic(windowHandle);
                    const bool maximizedBefore = !!::IsZoomed(windowHandle);
                    WINDOWPLACEMENT before{};
                    before.length = sizeof(before);
                    VERIFY_IS_TRUE(!!::GetWindowPlacement(windowHandle, &before));
                    window1->ExtendsContentIntoTitleBar = extend;
                    WINDOWPLACEMENT after{};
                    after.length = sizeof(after);
                    VERIFY_IS_TRUE(!!::GetWindowPlacement(windowHandle, &after));
                    VERIFY_IS_TRUE(!!::EqualRect(&before.rcNormalPosition, &after.rcNormalPosition));
                    VERIFY_ARE_EQUAL(presenterBefore, window1->AppWindow->Presenter->Kind);
                    VERIFY_ARE_EQUAL(minimizedBefore, !!::IsIconic(windowHandle));
                    VERIFY_ARE_EQUAL(maximizedBefore, !!::IsZoomed(windowHandle));
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    if (state == WindowState::Minimized || state == WindowState::Maximized)
                    {
                        ::ShowWindow(windowHandle, SW_RESTORE);
                    }
                    else
                    {
                        window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    RECT outerAfter{};
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerAfter));
                    VERIFY_ARE_EQUAL(restoredOuter.right - restoredOuter.left, outerAfter.right - outerAfter.left);
                    VERIFY_ARE_EQUAL(restoredOuter.bottom - restoredOuter.top, outerAfter.bottom - outerAfter.top,
                        L"A title-bar toggle in a non-restored state must not schedule a resize on restore");
                    VERIFY_IS_TRUE(extend ? window1->Bounds.Height > restoredClientHeight + 5.0 :
                        window1->Bounds.Height < restoredClientHeight - 5.0,
                        L"The changed chrome, not the previously assigned Height, determines restored client height");
                    VERIFY_ARE_EQUAL(static_cast<double>(window1->Bounds.Height), window1->Height);
                });
            }
        }
    }

    void WindowIntegrationTests::GetWindowWidthHeightInPresenterHonorsValueSetBeforeSwitching()
    {
        TestCleanupWrapper cleanup;

        // In FullScreen/CompactOverlay the getter reports restored size, not live presenter size.
        // A value set before switching presenters must still describe the size the window returns to.
        const double setWidth = 640.0;
        const double setHeight = 480.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        auto runForPresenter = [&](Microsoft::UI::Windowing::AppWindowPresenterKind presenterKind, const wchar_t* presenterName)
        {
            LOG_OUTPUT(L"===== Presenter: %s =====", presenterName);

            WindowAutoCloser window1;

            RunOnUIThread([&]()
            {
                window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L"  >"
                    L"  <StackPanel x:Name='rootPanel'/>"
                    L"</Window>")));
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            // Set Width/Height while in the default (Overlapped) presenter - applied to the live window.
            RunOnUIThread([&]()
            {
                window1->Width = setWidth;
                window1->Height = setHeight;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(areClose(setWidth, window1->Width), L"Sanity: normal-state Width should be the set value");
                VERIFY_IS_TRUE(areClose(setHeight, window1->Height), L"Sanity: normal-state Height should be the set value");
            });

            // Switch to the non-sizing presenter WITHOUT setting anything new.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Switching to %s (value was set beforehand)", presenterName);
                window1->AppWindow->SetPresenter(presenterKind);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                const double liveBoundsW = window1->Bounds.Width;
                const double liveBoundsH = window1->Bounds.Height;
                const double w = window1->Width;
                const double h = window1->Height;
                LOG_OUTPUT(L"%s: Bounds=%fx%f Width/Height=%fx%f (set was %fx%f)", presenterName, liveBoundsW, liveBoundsH, w, h, setWidth, setHeight);

                // The getter must still return the value we set before switching presenters.
                VERIFY_IS_TRUE(areClose(setWidth, w), L"Width should honor the value set before switching to the presenter");
                VERIFY_IS_TRUE(areClose(setHeight, h), L"Height should honor the value set before switching to the presenter");

                // Sanity: the presenter changed the live size, so the check above isn't vacuous.
                VERIFY_IS_FALSE(areClose(liveBoundsW, setWidth) && areClose(liveBoundsH, setHeight),
                    L"Presenter should have changed the live size relative to the set size");
            });

            // On return to Default, the window should be at the value we set.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Returning %s to the Default presenter", presenterName);
                window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"After return to Default: Width=%f Height=%f", window1->Width, window1->Height);
                VERIFY_IS_TRUE(areClose(setWidth, window1->Width), L"After return, width should be the set value");
                VERIFY_IS_TRUE(areClose(setHeight, window1->Height), L"After return, height should be the set value");
            });
        };

        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen, L"FullScreen");
        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay, L"CompactOverlay");
    }

    void WindowIntegrationTests::GetWindowWidthHeightInPresenterReflectsResizeBeforeSwitching()
    {
        TestCleanupWrapper cleanup;

        // A user resize supersedes an app-set size on presenter exit: once the app has opted
        // in, the getter in a non-sizing presenter reports the window's last *normal-state* size - so
        // a user resize that happens after the app sets Width/Height, but before switching presenters,
        // is reflected by the getter (and is what the window restores to), not the original set value.
        const double setWidth = 500.0;
        const double setHeight = 400.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        auto runForPresenter = [&](Microsoft::UI::Windowing::AppWindowPresenterKind presenterKind, const wchar_t* presenterName)
        {
            LOG_OUTPUT(L"===== Presenter: %s =====", presenterName);

            WindowAutoCloser window1;
            HWND windowHandle = nullptr;

            RunOnUIThread([&]()
            {
                window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L"  >"
                    L"  <StackPanel x:Name='rootPanel'/>"
                    L"</Window>")));
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                IWindowNative* windowNative = nullptr;
                VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                    __uuidof(IWindowNative), (void**)&windowNative));
                VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
                windowNative->Release();

                // App sets Width/Height (opts in).
                window1->Width = setWidth;
                window1->Height = setHeight;
            });
            TestServices::WindowHelper->WaitForIdle();

            // Simulate a user resize via a direct SetWindowPos to a clearly different window size.
            RunOnUIThread([&]()
            {
                ::SetWindowPos(windowHandle, nullptr, 0, 0, 820, 660, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            });
            TestServices::WindowHelper->WaitForIdle();

            // Capture the resized normal-state client size (what the window will restore to).
            double resizedWidth = 0, resizedHeight = 0;
            RunOnUIThread([&]()
            {
                resizedWidth = window1->Bounds.Width;
                resizedHeight = window1->Bounds.Height;
                LOG_OUTPUT(L"After user resize: Bounds=%fx%f (set was %fx%f)", resizedWidth, resizedHeight, setWidth, setHeight);

                // Sanity: the resize actually changed the size away from the set value.
                VERIFY_IS_FALSE(areClose(resizedWidth, setWidth), L"Resize should have changed the width away from the set value");
            });

            // Switch to the non-sizing presenter.
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Switching to %s", presenterName);
                window1->AppWindow->SetPresenter(presenterKind);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                const double w = window1->Width;
                const double h = window1->Height;
                LOG_OUTPUT(L"%s: Width/Height=%fx%f (resized was %fx%f, set was %fx%f)", presenterName, w, h, resizedWidth, resizedHeight, setWidth, setHeight);

                // The getter reports the resized (last normal) size, not the original set value.
                VERIFY_IS_TRUE(areClose(resizedWidth, w), L"Width should reflect the user resize, not the original set value");
                VERIFY_IS_TRUE(areClose(resizedHeight, h), L"Height should reflect the user resize, not the original set value");
                VERIFY_IS_FALSE(areClose(setWidth, w), L"Width should not be the superseded set value");
            });

            // On return to Default, the window is at the resized size (the OS restore).
            RunOnUIThread([&]()
            {
                window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::Default);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"After return to Default: Width=%f Height=%f", window1->Width, window1->Height);
                VERIFY_IS_TRUE(areClose(resizedWidth, window1->Width), L"After return, width should be the resized size");
                VERIFY_IS_TRUE(areClose(resizedHeight, window1->Height), L"After return, height should be the resized size");
            });
        };

        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen, L"FullScreen");
        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay, L"CompactOverlay");
    }

    void WindowIntegrationTests::RestoreFromMaximizedWithECITBIsExact()
    {
        TestCleanupWrapper cleanup;

        // Regression test for the cached-chrome restore path. With ExtendsContentIntoTitleBar on, set
        // a restore size while the window is maximized, then restore. The actual restored client size
        // (Window.Bounds) must match the requested size. This exercises the maximized restore path,
        // which converts the requested client size to a window rect using the chrome we measured from
        // the live window while it was normal (GetWindowRect - GetClientRect, which reflects ECITB's
        // WM_NCCALCSIZE handling) rather than synthesizing chrome from window styles.
        const double initialWidth = 640.0;
        const double initialHeight = 480.0;
        const double restoreWidth = 760.0;
        const double restoreHeight = 580.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        WindowAutoCloser window1;
        HWND windowHandle = nullptr;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Turn ECITB on and set an initial size in the normal state. This is where the runtime
        // measures and caches the true (ECITB-aware) chrome from the live window.
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();

            window1->ExtendsContentIntoTitleBar = true;
            window1->Width = initialWidth;
            window1->Height = initialHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Normal+ECITB before maximize: Bounds=%fx%f", window1->Bounds.Width, window1->Bounds.Height);
            VERIFY_IS_TRUE(areClose(initialWidth, window1->Bounds.Width), L"Initial client width should match in normal state");
            VERIFY_IS_TRUE(areClose(initialHeight, window1->Bounds.Height), L"Initial client height should match in normal state");
        });

        // Maximize, set a new restore size while maximized, then restore.
        RunOnUIThread([&]()
        {
            ::ShowWindow(windowHandle, SW_MAXIMIZE);
            VERIFY_IS_TRUE(!!::IsZoomed(windowHandle), L"Window should be maximized");

            window1->Width = restoreWidth;
            window1->Height = restoreHeight;

            // Getter reports the restore size while maximized.
            VERIFY_IS_TRUE(areClose(restoreWidth, window1->Width), L"Getter should report restore width while maximized");
            VERIFY_IS_TRUE(areClose(restoreHeight, window1->Height), L"Getter should report restore height while maximized");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            ::ShowWindow(windowHandle, SW_RESTORE);
            VERIFY_IS_FALSE(!!::IsZoomed(windowHandle), L"Window should be restored");
        });
        TestServices::WindowHelper->WaitForIdle();

        // The live restored client area (Bounds) must match the requested restore size exactly
        // (within rounding tolerance). If the ECITB chrome were mishandled, the window would come
        // back ~31 DIP off in height.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After restore: Bounds=%fx%f Width/Height=%fx%f", window1->Bounds.Width, window1->Bounds.Height, window1->Width, window1->Height);
            VERIFY_IS_TRUE(areClose(restoreWidth, window1->Bounds.Width), L"Restored client width should match the requested restore width");
            VERIFY_IS_TRUE(areClose(restoreHeight, window1->Bounds.Height), L"Restored client height should match the requested restore height");
        });
    }

    void WindowIntegrationTests::GetWindowWidthHeightHonorsValueSetSameTurnAsPresenterSwitch()
    {
        TestCleanupWrapper cleanup;

        // Regression for the same-turn edge: an app sets Width/Height and then switches to a
        // non-sizing presenter in the *same* message-loop turn, with no intervening idle. The
        // deferred WM_SIZE capture hasn't run yet by the time the presenter changes, so the getter
        // must rely on the size the setter recorded synchronously. (The other presenter tests put a
        // WaitForIdle between the set and the switch, so they don't exercise this path.)
        const double setWidth = 540.0;
        const double setHeight = 420.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        auto runForPresenter = [&](Microsoft::UI::Windowing::AppWindowPresenterKind presenterKind, const wchar_t* presenterName)
        {
            LOG_OUTPUT(L"===== Presenter: %s =====", presenterName);

            WindowAutoCloser window1;

            RunOnUIThread([&]()
            {
                window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L"  >"
                    L"  <StackPanel x:Name='rootPanel'/>"
                    L"</Window>")));
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            // Set Width/Height AND switch presenter in the same turn - deliberately no WaitForIdle
            // between them, so the deferred WM_SIZE capture can't have run.
            RunOnUIThread([&]()
            {
                window1->Width = setWidth;
                window1->Height = setHeight;
                window1->AppWindow->SetPresenter(presenterKind);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                const double w = window1->Width;
                const double h = window1->Height;
                LOG_OUTPUT(L"%s: Width/Height=%fx%f (set was %fx%f, live Bounds=%fx%f)", presenterName, w, h, setWidth, setHeight, window1->Bounds.Width, window1->Bounds.Height);

                VERIFY_IS_TRUE(areClose(setWidth, w), L"Width should honor the value set in the same turn as the presenter switch");
                VERIFY_IS_TRUE(areClose(setHeight, h), L"Height should honor the value set in the same turn as the presenter switch");
            });
        };

        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen, L"FullScreen");
        runForPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::CompactOverlay, L"CompactOverlay");
    }

    void WindowIntegrationTests::SimulatedUserDragResizeIsTrackedForPresenter()
    {
        TestCleanupWrapper cleanup;

        // A user border-drag fires a burst of WM_SIZE between WM_ENTERSIZEMOVE and WM_EXITSIZEMOVE.
        // The runtime suppresses the per-frame restore-size capture during the drag (to avoid
        // enqueuing a dispatcher callback per frame) and captures once at WM_EXITSIZEMOVE. This test
        // simulates that bracketing and verifies the final dragged size is captured: in a non-sizing
        // presenter the getter must report the dragged size, not the pre-drag size. If the
        // WM_EXITSIZEMOVE capture were missing, the getter would report the stale pre-drag value.
        const double preDragWidth = 500.0;
        const double preDragHeight = 400.0;
        const double tolerance = 2.0;
        auto areClose = [tolerance](double a, double b) { return std::abs(a - b) <= tolerance; };

        WindowAutoCloser window1;
        HWND windowHandle = nullptr;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  >"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Establish a known pre-drag tracked size.
        RunOnUIThread([&]()
        {
            IWindowNative* windowNative = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(
                __uuidof(IWindowNative), (void**)&windowNative));
            VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
            windowNative->Release();

            window1->Width = preDragWidth;
            window1->Height = preDragHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Simulate a user drag-resize: bracket a SetWindowPos with WM_ENTERSIZEMOVE / WM_EXITSIZEMOVE,
        // exactly as the modal move/size loop would. During the bracket the per-frame capture is
        // suppressed; the capture happens on WM_EXITSIZEMOVE.
        RunOnUIThread([&]()
        {
            ::SendMessageW(windowHandle, WM_ENTERSIZEMOVE, 0, 0);
            ::SetWindowPos(windowHandle, nullptr, 0, 0, 820, 660, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            ::SendMessageW(windowHandle, WM_EXITSIZEMOVE, 0, 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        double draggedClientW = 0, draggedClientH = 0;
        RunOnUIThread([&]()
        {
            draggedClientW = window1->Bounds.Width;
            draggedClientH = window1->Bounds.Height;
            LOG_OUTPUT(L"After simulated drag: Bounds=%fx%f (pre-drag was %fx%f)", draggedClientW, draggedClientH, preDragWidth, preDragHeight);

            // Sanity: the drag actually changed the size away from the pre-drag value.
            VERIFY_IS_FALSE(areClose(draggedClientW, preDragWidth), L"Drag should have changed the width away from the pre-drag value");
        });

        RunOnUIThread([&]()
        {
            window1->AppWindow->SetPresenter(Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double w = window1->Width;
            const double h = window1->Height;
            LOG_OUTPUT(L"In FullScreen after drag: Width/Height=%fx%f (dragged was %fx%f)", w, h, draggedClientW, draggedClientH);

            VERIFY_IS_TRUE(areClose(draggedClientW, w), L"Width in presenter should reflect the dragged size captured at WM_EXITSIZEMOVE");
            VERIFY_IS_TRUE(areClose(draggedClientH, h), L"Height in presenter should reflect the dragged size captured at WM_EXITSIZEMOVE");
            VERIFY_IS_FALSE(areClose(preDragWidth, w), L"Width should not be the stale pre-drag value");
        });
    }

    void WindowIntegrationTests::MinMaxSizeGetSet()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Check the liberal defaults -----");
            VERIFY_ARE_EQUAL(0.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(0.0, window1->MinHeight);
            VERIFY_IS_TRUE(std::isinf(window1->MaxWidth) && window1->MaxWidth > 0.0);
            VERIFY_IS_TRUE(std::isinf(window1->MaxHeight) && window1->MaxHeight > 0.0);

            LOG_OUTPUT(L"----- Set and read back valid values -----");
            window1->MinWidth = 320.0;
            window1->MinHeight = 240.0;
            window1->MaxWidth = 1600.0;
            window1->MaxHeight = 1200.0;

            VERIFY_ARE_EQUAL(320.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(240.0, window1->MinHeight);
            VERIFY_ARE_EQUAL(1600.0, window1->MaxWidth);
            VERIFY_ARE_EQUAL(1200.0, window1->MaxHeight);

            LOG_OUTPUT(L"----- Min=0 removes the minimum, Max=+Infinity removes the maximum -----");
            window1->MinWidth = 0.0;
            window1->MaxWidth = std::numeric_limits<double>::infinity();
            VERIFY_ARE_EQUAL(0.0, window1->MinWidth);
            VERIFY_IS_TRUE(std::isinf(window1->MaxWidth) && window1->MaxWidth > 0.0);

            LOG_OUTPUT(L"----- Min wins over max for effective sizing, but both stored values are preserved -----");
            window1->MinWidth = 500.0;
            window1->MaxWidth = 300.0;
            VERIFY_ARE_EQUAL(500.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(300.0, window1->MaxWidth);
        });
    }

    void WindowIntegrationTests::MinMaxSizeInvalidValuesThrow()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            const double posInf = std::numeric_limits<double>::infinity();
            const double negInf = -std::numeric_limits<double>::infinity();

            LOG_OUTPUT(L"----- Min rejects negative, NaN, and both infinities -----");
            VERIFY_THROWS_WINRT(window1->MinWidth = -1.0, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window1->MinHeight = nan, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window1->MinWidth = posInf, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window1->MinHeight = negInf, Platform::InvalidArgumentException^);

            LOG_OUTPUT(L"----- Max rejects negative, NaN, and negative infinity, but allows positive infinity -----");
            VERIFY_THROWS_WINRT(window1->MaxWidth = -1.0, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window1->MaxHeight = nan, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(window1->MaxWidth = negInf, Platform::InvalidArgumentException^);
            window1->MaxHeight = posInf; // no throw

            LOG_OUTPUT(L"----- A rejected set must not change the stored value -----");
            window1->MinWidth = 200.0;
            VERIFY_THROWS_WINRT(window1->MinWidth = -5.0, Platform::InvalidArgumentException^);
            VERIFY_ARE_EQUAL(200.0, window1->MinWidth);
        });
    }

    void WindowIntegrationTests::SetMinMaxSizeInMarkup()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  MinWidth='320' MinHeight='240' MaxWidth='1600' MaxHeight='1200'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Check the Min/Max size properties set in markup -----");
            VERIFY_ARE_EQUAL(320.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(240.0, window1->MinHeight);
            VERIFY_ARE_EQUAL(1600.0, window1->MaxWidth);
            VERIFY_ARE_EQUAL(1200.0, window1->MaxHeight);
        });
    }

    void WindowIntegrationTests::MinMaxSizeSurvivesPresenterSwap()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Helper: fetch the window's current presenter as an OverlappedPresenter (or null if it's some other kind).
        auto currentOverlapped = [&]() -> OverlappedPresenter^
        {
            AppWindow^ appWindow = window1->AppWindow;
            VERIFY_IS_NOT_NULL(appWindow);
            return dynamic_cast<OverlappedPresenter^>(appWindow->Presenter);
        };

        // Captured from the baseline presenter so we can confirm the *same* pixel value survives the
        // presenter churn (not just that some non-null value came back).
        int baselineMinWidthPx = 0;
        int baselineMaxWidthPx = 0;
        OverlappedPresenter^ presenterBeforeReset = nullptr;

        // A window starts life with an OverlappedPresenter. Setting a constraint while overlapped should
        // push straight through to that presenter (no swap needed).
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Baseline: constraints set while overlapped land on the overlapped presenter -----");
            OverlappedPresenter^ op = currentOverlapped();
            VERIFY_IS_NOT_NULL(op); // a fresh window is overlapped

            window1->MinWidth = 400.0;
            window1->MaxWidth = 900.0;

            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);

            baselineMinWidthPx = op->PreferredMinimumWidth->Value;
            baselineMaxWidthPx = op->PreferredMaximumWidth->Value;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Direction 1: overlapped -> compact overlay. There is no OverlappedPresenter now, so a constraint
        // we set here has to be *stored* and applied later. Then come back to overlapped and confirm both the
        // old (MinWidth/MaxWidth) and the new (MinHeight) constraints show up on the (brand new) presenter.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- overlapped -> compact overlay: set a constraint while deferred -----");
            AppWindow^ appWindow = window1->AppWindow;
            appWindow->SetPresenter(AppWindowPresenterKind::CompactOverlay);

            // No overlapped presenter right now - this value is stored, not pushed.
            VERIFY_IS_NULL(currentOverlapped());
            window1->MinHeight = 300.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- compact overlay -> overlapped: deferred constraints get re-applied -----");
            AppWindow^ appWindow = window1->AppWindow;
            appWindow->SetPresenter(AppWindowPresenterKind::Overlapped);
        });
        // The re-apply happens on the AppWindow.Changed callback, which is raised while the message queue
        // drains - so wait for idle before reading the presenter back.
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            OverlappedPresenter^ op = currentOverlapped();
            VERIFY_IS_NOT_NULL(op);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);  // from the baseline, re-applied onto the new presenter
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight); // set while in compact overlay, applied on the way back

            // It's not just non-null - it's the *same* pixel value we saw on the original presenter. DPI is
            // constant across the swap, so the pixel constraint should round-trip exactly.
            VERIFY_ARE_EQUAL(baselineMinWidthPx, op->PreferredMinimumWidth->Value);
            VERIFY_ARE_EQUAL(baselineMaxWidthPx, op->PreferredMaximumWidth->Value);

            // The public getters report the stored DIP values, untouched by all the presenter churn.
            VERIFY_ARE_EQUAL(400.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(300.0, window1->MinHeight);
            VERIFY_ARE_EQUAL(900.0, window1->MaxWidth);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Direction 2: overlapped -> full screen -> overlapped, without touching any constraint in between.
        // The round trip must leave the constraints intact (idempotent re-apply).
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- overlapped -> full screen -----");
            AppWindow^ appWindow = window1->AppWindow;
            appWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
            VERIFY_IS_NULL(currentOverlapped());
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- full screen -> overlapped: constraints survive the round trip -----");
            AppWindow^ appWindow = window1->AppWindow;
            appWindow->SetPresenter(AppWindowPresenterKind::Overlapped);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            OverlappedPresenter^ op = currentOverlapped();
            VERIFY_IS_NOT_NULL(op);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Direction 3: clearing constraints (Min=0, Max=+Infinity) while a non-overlapped presenter is active
        // must also be honored when we come back - i.e. the presenter ends up with no min/max.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- overlapped -> compact overlay: clear the width constraints while deferred -----");
            AppWindow^ appWindow = window1->AppWindow;
            presenterBeforeReset = currentOverlapped();
            appWindow->SetPresenter(AppWindowPresenterKind::CompactOverlay);

            window1->MinWidth = 0.0;                                        // remove the minimum
            window1->MaxWidth = std::numeric_limits<double>::infinity();    // remove the maximum
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            AppWindow^ appWindow = window1->AppWindow;
            // Return to the presenter with the old size constraints, so the test verifies that reset clears them.
            appWindow->SetPresenter(presenterBeforeReset);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- compact overlay -> overlapped: cleared width constraints stay cleared, height stays set -----");
            OverlappedPresenter^ op = currentOverlapped();
            VERIFY_IS_NOT_NULL(op);
            VERIFY_IS_NULL(op->PreferredMinimumWidth);      // cleared on the way back to overlapped
            VERIFY_IS_NULL(op->PreferredMaximumWidth);      // cleared on the way back to overlapped
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight); // never cleared

            VERIFY_ARE_EQUAL(0.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(300.0, window1->MinHeight);
            VERIFY_IS_TRUE(std::isinf(window1->MaxWidth) && window1->MaxWidth > 0.0);

            // WinUI no longer owns MinWidth, so setting MinHeight must not overwrite the MinWidth value
            // the app sets directly on the presenter.
            op->PreferredMinimumWidth = ref new Platform::Box<int>(500);
            window1->MinHeight = 310.0;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_ARE_EQUAL(500, op->PreferredMinimumWidth->Value);
            VERIFY_ARE_EQUAL(310.0, window1->MinHeight);
        });
    }

    void WindowIntegrationTests::MinMaxSizeClampsWindowSize()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Minimum: asking for a window far smaller than the minimum must be clamped back up.
        // We read the presenter's pushed value (physical, outer-window pixels) and compare against it,
        // so the check is DPI-independent - it works at 100%, 150%, 200%, whatever.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Shrinking below MinWidth/MinHeight is clamped up -----");
            AppWindow^ appWindow = window1->AppWindow;
            VERIFY_IS_NOT_NULL(appWindow);

            window1->MinWidth = 600.0;
            window1->MinHeight = 500.0;

            OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(appWindow->Presenter);
            VERIFY_IS_NOT_NULL(op);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            const int minW = op->PreferredMinimumWidth->Value;
            const int minH = op->PreferredMinimumHeight->Value;

            ::Windows::Graphics::SizeInt32 tiny;
            tiny.Width = 50;
            tiny.Height = 50;
            appWindow->Resize(tiny);

            ::Windows::Graphics::SizeInt32 sz = appWindow->Size;
            LOG_OUTPUT(L"    requested 50x50 -> got %dx%d (min is %dx%d)", sz.Width, sz.Height, minW, minH);

            // A small rounding slack keeps this off the razor's edge without letting a real 50px result pass.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(sz.Width, minW - 4);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(sz.Height, minH - 4);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Maximum: asking for a window far larger than the maximum must be clamped back down.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Growing beyond MaxWidth/MaxHeight is clamped down -----");
            AppWindow^ appWindow = window1->AppWindow;

            // Drop the minimum so it doesn't fight the maximum, then set a small maximum.
            window1->MinWidth = 0.0;
            window1->MinHeight = 0.0;
            window1->MaxWidth = 400.0;
            window1->MaxHeight = 350.0;

            OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(appWindow->Presenter);
            VERIFY_IS_NOT_NULL(op);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);
            const int maxW = op->PreferredMaximumWidth->Value;
            const int maxH = op->PreferredMaximumHeight->Value;

            ::Windows::Graphics::SizeInt32 huge;
            huge.Width = 5000;
            huge.Height = 5000;
            appWindow->Resize(huge);

            ::Windows::Graphics::SizeInt32 sz = appWindow->Size;
            LOG_OUTPUT(L"    requested 5000x5000 -> got %dx%d (max is %dx%d)", sz.Width, sz.Height, maxW, maxH);

            // It clearly didn't honor 5000, and it landed at (about) the maximum we set.
            VERIFY_IS_LESS_THAN(sz.Width, 5000);
            VERIFY_IS_LESS_THAN(sz.Height, 5000);
            VERIFY_IS_LESS_THAN_OR_EQUAL(sz.Width, maxW + 4);
            VERIFY_IS_LESS_THAN_OR_EQUAL(sz.Height, maxH + 4);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void WindowIntegrationTests::MinMaxSizeLeavesUnsetConstraintsAlone()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Setting one Window constraint must not disturb the presenter constraints the app manages directly -----");
            AppWindow^ appWindow = window1->AppWindow;
            VERIFY_IS_NOT_NULL(appWindow);

            OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(appWindow->Presenter);
            VERIFY_IS_NOT_NULL(op);

            // The app configures a couple of presenter constraints directly, bypassing the Window API entirely.
            op->PreferredMinimumHeight = ref new Platform::Box<int>(700);
            op->PreferredMaximumHeight = ref new Platform::Box<int>(1500);

            // The app opts into exactly one Window constraint.
            window1->MinWidth = 400.0;

            // We applied the property the app set through us...
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);

            // ...and left the ones it manages directly completely untouched (not overwritten with null).
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            VERIFY_ARE_EQUAL(700, op->PreferredMinimumHeight->Value);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);
            VERIFY_ARE_EQUAL(1500, op->PreferredMaximumHeight->Value);

            // MaxWidth was never set through the Window API, so we never wrote it.
            VERIFY_IS_NULL(op->PreferredMaximumWidth);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void WindowIntegrationTests::MinMaxSizeTracksTitleBarToggle()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel x:Name='rootPanel'/>"
                L"</Window>")));

            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"----- Constraints re-apply when ExtendsContentIntoTitleBar toggles -----");
            AppWindow^ appWindow = window1->AppWindow;
            VERIFY_IS_NOT_NULL(appWindow);
            OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(appWindow->Presenter);
            VERIFY_IS_NOT_NULL(op);

            // Start with the standard title bar and a minimum height constraint. The constraint is a
            // *client-area* size in DIPs; we push it to the presenter as an *outer-window* pixel value,
            // which folds in the non-client chrome (caption + borders).
            window1->ExtendsContentIntoTitleBar = false;
            window1->MinHeight = 500.0;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            const int minHeightStandardChrome = op->PreferredMinimumHeight->Value;

            // Enabling ExtendsContentIntoTitleBar folds the caption into the client area, so the
            // non-client chrome shrinks. The same 500-DIP client minimum must now map to a smaller
            // outer-window pixel minimum. If we didn't re-apply on the toggle this value would be stale
            // (unchanged), leaving the enforced minimum off by about the caption height.
            window1->ExtendsContentIntoTitleBar = true;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            const int minHeightExtendedChrome = op->PreferredMinimumHeight->Value;

            LOG_OUTPUT(L"    presenter min height: standard chrome=%d, extended chrome=%d", minHeightStandardChrome, minHeightExtendedChrome);

            // The constraint tracked the chrome change instead of drifting.
            VERIFY_IS_LESS_THAN(minHeightExtendedChrome, minHeightStandardChrome);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void WindowIntegrationTests::MinMaxSizeTitleBarTogglePreservesHeight()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(ref new xaml::Window());
            window1->Content = ref new xaml_controls::Grid();
            window1->ExtendsContentIntoTitleBar = true;
            window1->Height = 200.0;
            window1->MaxHeight = 200.0;
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreClose(200.0f, window1->Bounds.Height, 2.0f /*tolerance*/));

            // Turning ExtendsContentIntoTitleBar off moves the caption back out of the client area, so the
            // window chrome grows. If WinUI kept the old maximum, which was computed for the smaller chrome,
            // the window would be clamped and the client would lose about one caption height.
            window1->ExtendsContentIntoTitleBar = false;
            LOG_OUTPUT(L"Client height after ExtendsContentIntoTitleBar off: %f", window1->Bounds.Height);
            VERIFY_IS_TRUE(ControlHelper::AreClose(200.0f, window1->Bounds.Height, 2.0f /*tolerance*/));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreClose(200.0f, window1->Bounds.Height, 2.0f /*tolerance*/));
        });
    }

    void WindowIntegrationTests::MinMaxSizeTitleBarToggleKeepsHandlerSize()
    {
        TestCleanupWrapper cleanup;

        for (const bool changeHeight : { false, true })
        {
            LOG_OUTPUT(L"Title-bar resize handler changes height=%d", changeHeight);
            WindowAutoCloser window1;
            auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
            bool resizedInHandler = false;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->ExtendsContentIntoTitleBar = false;
                window1->Width = 400.0;
                window1->Height = 300.0;
                if (changeHeight)
                {
                    // Refreshing this maximum after the caption enters the client area resizes the height.
                    window1->MaxHeight = 300.0;
                }
                else
                {
                    // This size constraint needs a refresh but does not change the height.
                    window1->MinHeight = 100.0;
                }
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                sizeChangedRegistration.Attach(window1.get(),
                    ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                        [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^ args)
                        {
                            // Change height when the new maximum takes effect. In the width-only case,
                            // resize when the caption first becomes part of the client area instead.
                            const bool resizeNow = changeHeight ?
                                ControlHelper::AreClose(300.0f, args->Size.Height, 2.0f /*tolerance*/) :
                                args->Size.Height > 305.0f;
                            if (!resizedInHandler && resizeNow)
                            {
                                resizedInHandler = true;
                                window1->Width = 700.0;
                                if (changeHeight)
                                {
                                    window1->Height = 250.0;
                                }
                            }
                        }));
                window1->ExtendsContentIntoTitleBar = true;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(resizedInHandler, L"The title-bar update must run the resize handler.");
                VERIFY_IS_TRUE(ControlHelper::AreClose(700.0f, window1->Bounds.Width, 2.0f /*tolerance*/),
                    L"Preserving client height must not restore the old width.");
                VERIFY_IS_TRUE(ControlHelper::AreClose(changeHeight ? 250.0f : 300.0f,
                    window1->Bounds.Height, 2.0f /*tolerance*/),
                    L"Keep the handler's new height, or preserve the original height after a width-only change.");
            });
        }
    }

    void WindowIntegrationTests::MinMaxSizeResetReleasesOwnership()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;

        RunOnUIThread([&]()
        {
            window1.Attach(ref new xaml::Window());
            window1->Content = ref new xaml_controls::Grid();
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
            VERIFY_IS_NOT_NULL(op);

            window1->MinWidth = 400.0;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);

            // Resetting to the default clears the presenter value, and WinUI stops owning MinWidth.
            window1->MinWidth = 0.0;
            VERIFY_IS_NULL(op->PreferredMinimumWidth);
            VERIFY_ARE_EQUAL(0.0, window1->MinWidth);

            // WinUI no longer owns MinWidth, so setting MaxHeight must not clear the MinWidth value the app
            // sets directly on the presenter.
            op->PreferredMinimumWidth = ref new Platform::Box<int>(500);
            window1->MaxHeight = 2000.0;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_ARE_EQUAL(500, op->PreferredMinimumWidth->Value);

            // Resetting a property WinUI never owned must also leave the presenter value alone.
            op->PreferredMaximumWidth = ref new Platform::Box<int>(1500);
            window1->MaxWidth = std::numeric_limits<double>::infinity();
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
            VERIFY_ARE_EQUAL(1500, op->PreferredMaximumWidth->Value);

            // Setting a non-default value takes ownership again and overwrites the value the app set on the
            // presenter.
            window1->MinWidth = 300.0;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_ARE_NOT_EQUAL(500, op->PreferredMinimumWidth->Value);
            VERIFY_ARE_EQUAL(300.0, window1->MinWidth);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void WindowIntegrationTests::MinMaxSizeSettersOnlyUpdateMatchingConstraint()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        enum class Constraint { MinWidth, MinHeight, MaxWidth, MaxHeight };
        for (const bool reset : { false, true })
        {
            for (const auto constraint : { Constraint::MinWidth, Constraint::MinHeight, Constraint::MaxWidth, Constraint::MaxHeight })
            {
                const int changedIndex = static_cast<int>(constraint);
                LOG_OUTPUT(L"Size constraint=%d, reset=%d", changedIndex, reset);
                WindowAutoCloser window1;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    window1->Content = ref new xaml_controls::Grid();
                    window1->Width = 400.0;
                    window1->Height = 300.0;
                    window1->MinWidth = 100.0;
                    window1->MinHeight = 100.0;
                    window1->MaxWidth = 1000.0;
                    window1->MaxHeight = 1000.0;
                    window1->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
                    VERIFY_IS_NOT_NULL(op);

                    // Use different presenter values to detect unwanted updates. WinUI manages all four
                    // size constraints, but a setter must update only the corresponding presenter property.
                    const int markerPixels[] =
                    {
                        op->PreferredMinimumWidth->Value - 1,
                        op->PreferredMinimumHeight->Value - 1,
                        op->PreferredMaximumWidth->Value + 1,
                        op->PreferredMaximumHeight->Value + 1
                    };
                    op->PreferredMinimumWidth = ref new Platform::Box<int>(markerPixels[0]);
                    op->PreferredMinimumHeight = ref new Platform::Box<int>(markerPixels[1]);
                    op->PreferredMaximumWidth = ref new Platform::Box<int>(markerPixels[2]);
                    op->PreferredMaximumHeight = ref new Platform::Box<int>(markerPixels[3]);

                    const bool isMinimum = constraint == Constraint::MinWidth || constraint == Constraint::MinHeight;
                    double value = isMinimum ? 200.0 : 900.0;
                    if (reset)
                    {
                        value = isMinimum ? 0.0 : std::numeric_limits<double>::infinity();
                    }
                    switch (constraint)
                    {
                    case Constraint::MinWidth: window1->MinWidth = value; break;
                    case Constraint::MinHeight: window1->MinHeight = value; break;
                    case Constraint::MaxWidth: window1->MaxWidth = value; break;
                    case Constraint::MaxHeight: window1->MaxHeight = value; break;
                    }

                    // Use -1 to identify a cleared size constraint, since valid presenter size constraints are nonnegative.
                    const int actualPixels[] =
                    {
                        op->PreferredMinimumWidth ? op->PreferredMinimumWidth->Value : -1,
                        op->PreferredMinimumHeight ? op->PreferredMinimumHeight->Value : -1,
                        op->PreferredMaximumWidth ? op->PreferredMaximumWidth->Value : -1,
                        op->PreferredMaximumHeight ? op->PreferredMaximumHeight->Value : -1
                    };
                    for (int i = 0; i < 4; ++i)
                    {
                        if (i != changedIndex)
                        {
                            VERIFY_ARE_EQUAL(markerPixels[i], actualPixels[i], L"A setter must leave other presenter size constraints unchanged.");
                        }
                        else if (reset)
                        {
                            VERIFY_ARE_EQUAL(-1, actualPixels[i]);
                        }
                        else if (isMinimum)
                        {
                            VERIFY_IS_GREATER_THAN(actualPixels[i], markerPixels[i]);
                        }
                        else
                        {
                            VERIFY_IS_GREATER_THAN_OR_EQUAL(actualPixels[i], 0);
                            VERIFY_IS_LESS_THAN(actualPixels[i], markerPixels[i]);
                        }
                    }

                    // A title-bar change must refresh every size constraint that WinUI still manages.
                    window1->ExtendsContentIntoTitleBar = true;
                    const int refreshedPixels[] =
                    {
                        op->PreferredMinimumWidth ? op->PreferredMinimumWidth->Value : -1,
                        op->PreferredMinimumHeight ? op->PreferredMinimumHeight->Value : -1,
                        op->PreferredMaximumWidth ? op->PreferredMaximumWidth->Value : -1,
                        op->PreferredMaximumHeight ? op->PreferredMaximumHeight->Value : -1
                    };
                    for (int i = 0; i < 4; ++i)
                    {
                        if (reset && i == changedIndex)
                        {
                            VERIFY_ARE_EQUAL(-1, refreshedPixels[i]);
                        }
                        else
                        {
                            VERIFY_IS_GREATER_THAN_OR_EQUAL(refreshedPixels[i], 0);
                            VERIFY_ARE_NOT_EQUAL(markerPixels[i], refreshedPixels[i]);
                        }
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
        }
    }

    void WindowIntegrationTests::MinMaxSizeSameValueAssignmentsDoNothing()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        for (const bool repeatDefaults : { false, true })
        {
            LOG_OUTPUT(L"Repeat default values=%d", repeatDefaults);
            WindowAutoCloser window1;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->Width = 400.0;
                window1->Height = 300.0;
                window1->MinWidth = 100.0;
                window1->MinHeight = 100.0;
                window1->MaxWidth = 1000.0;
                window1->MaxHeight = 1000.0;
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                const double minimum = repeatDefaults ? 0.0 : 100.0;
                const double maximum = repeatDefaults ? std::numeric_limits<double>::infinity() : 1000.0;
                if (repeatDefaults)
                {
                    window1->MinWidth = minimum;
                    window1->MinHeight = minimum;
                    window1->MaxWidth = maximum;
                    window1->MaxHeight = maximum;
                }

                OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
                VERIFY_IS_NOT_NULL(op);

                // Change presenter size constraints to detect whether repeated Window values incorrectly reapply them.
                op->PreferredMinimumWidth = ref new Platform::Box<int>(50);
                op->PreferredMinimumHeight = ref new Platform::Box<int>(60);
                op->PreferredMaximumWidth = ref new Platform::Box<int>(4000);
                op->PreferredMaximumHeight = ref new Platform::Box<int>(4100);

                window1->MinWidth = minimum;
                window1->MinHeight = minimum;
                window1->MaxWidth = maximum;
                window1->MaxHeight = maximum;

                VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
                VERIFY_ARE_EQUAL(50, op->PreferredMinimumWidth->Value);
                VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
                VERIFY_ARE_EQUAL(60, op->PreferredMinimumHeight->Value);
                VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
                VERIFY_ARE_EQUAL(4000, op->PreferredMaximumWidth->Value);
                VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);
                VERIFY_ARE_EQUAL(4100, op->PreferredMaximumHeight->Value);
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void WindowIntegrationTests::MinMaxSizeTracksTitleBarToggleInNonRestoredState()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        const double minimumHeightDips = 200.0;
        const double maximumHeightDips = 300.0;
        for (const bool maximize : { false, true })
        {
            for (const bool initiallyExtended : { false, true })
            {
                LOG_OUTPUT(L"Maximized=%d, initially extended=%d", maximize, initiallyExtended);
                WindowAutoCloser window1;
                HWND windowHandle = nullptr;
                int appliedMinimumHeightPixels = 0;
                int appliedMaximumHeightPixels = 0;

                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    window1->Content = ref new xaml_controls::Grid();
                    window1->ExtendsContentIntoTitleBar = initiallyExtended;
                    window1->Width = 400.0;
                    window1->Height = maximumHeightDips;
                    window1->MinHeight = minimumHeightDips;
                    window1->MaxHeight = maximumHeightDips;
                    windowHandle = GetWindowHandle(window1.get());
                    window1->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    ::ShowWindow(windowHandle, maximize ? SW_MAXIMIZE : SW_MINIMIZE);
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(maximize ? !!::IsZoomed(windowHandle) : !!::IsIconic(windowHandle));
                    window1->ExtendsContentIntoTitleBar = !initiallyExtended;
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(maximize ? !!::IsZoomed(windowHandle) : !!::IsIconic(windowHandle));
                    OverlappedPresenter^ op = dynamic_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
                    VERIFY_IS_NOT_NULL(op);
                    VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
                    VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);

                    // Save the size constraints before restoring. A restore can recalculate them and hide a wrong
                    // conversion made while the window was minimized or maximized.
                    appliedMinimumHeightPixels = op->PreferredMinimumHeight->Value;
                    appliedMaximumHeightPixels = op->PreferredMaximumHeight->Value;
                    ::ShowWindow(windowHandle, SW_RESTORE);
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VERIFY_IS_FALSE(!!::IsZoomed(windowHandle));
                    VERIFY_IS_FALSE(!!::IsIconic(windowHandle));
                    RECT outerRect{};
                    RECT clientRect{};
                    VERIFY_IS_TRUE(!!::GetWindowRect(windowHandle, &outerRect));
                    VERIFY_IS_TRUE(!!::GetClientRect(windowHandle, &clientRect));

                    // Measure the restored frame rather than assuming fixed caption and border sizes.
                    const int clientHeightPixels = clientRect.bottom - clientRect.top;
                    const int chromeHeightPixels = (outerRect.bottom - outerRect.top) - clientHeightPixels;
                    const float scale = static_cast<float>(::GetDpiForWindow(windowHandle)) / USER_DEFAULT_SCREEN_DPI;
                    const int minimumClientHeightPixels = static_cast<int>(std::lround(minimumHeightDips * scale));
                    const int maximumClientHeightPixels = static_cast<int>(std::lround(maximumHeightDips * scale));
                    LOG_OUTPUT(L"Applied size constraints min/max=%d/%d, restored frame=%d, client height=%d",
                        appliedMinimumHeightPixels, appliedMaximumHeightPixels, chromeHeightPixels, clientHeightPixels);
                    VERIFY_ARE_EQUAL(minimumClientHeightPixels + chromeHeightPixels, appliedMinimumHeightPixels);
                    VERIFY_ARE_EQUAL(maximumClientHeightPixels + chromeHeightPixels, appliedMaximumHeightPixels);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(clientHeightPixels, maximumClientHeightPixels + 1);
                });
            }
        }
    }

    void WindowIntegrationTests::MinMaxSizeSurvivesPresenterReplacement()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;
        OverlappedPresenter^ replacement = nullptr;
        const double minWidth = 320.25;
        const double minHeight = 240.375;
        const double maxWidth = 900.5;
        const double maxHeight = 700.625;

        RunOnUIThread([&]()
        {
            window1.Attach(ref new xaml::Window());
            window1->Content = ref new xaml_controls::Grid();
            window1->Width = 400.0;
            window1->Height = 300.0;
            window1->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        auto verifyConvertedConstraints = [&]()
        {
            OverlappedPresenter^ op = safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
            const HWND hwnd = GetWindowHandle(window1.get());
            RECT outer{};
            RECT client{};
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &outer));
            VERIFY_IS_TRUE(!!::GetClientRect(hwnd, &client));
            const int chromeWidth = (outer.right - outer.left) - (client.right - client.left);
            const int chromeHeight = (outer.bottom - outer.top) - (client.bottom - client.top);
            const double scale = static_cast<double>(::GetDpiForWindow(hwnd)) / USER_DEFAULT_SCREEN_DPI;
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);
            VERIFY_IS_TRUE(std::abs(op->PreferredMinimumWidth->Value - (minWidth * scale + chromeWidth)) <= 1.0);
            VERIFY_IS_TRUE(std::abs(op->PreferredMinimumHeight->Value - (minHeight * scale + chromeHeight)) <= 1.0);
            VERIFY_IS_TRUE(std::abs(op->PreferredMaximumWidth->Value - (maxWidth * scale + chromeWidth)) <= 1.0);
            VERIFY_IS_TRUE(std::abs(op->PreferredMaximumHeight->Value - (maxHeight * scale + chromeHeight)) <= 1.0);
            VERIFY_ARE_EQUAL(minWidth, window1->MinWidth);
            VERIFY_ARE_EQUAL(minHeight, window1->MinHeight);
            VERIFY_ARE_EQUAL(maxWidth, window1->MaxWidth);
            VERIFY_ARE_EQUAL(maxHeight, window1->MaxHeight);
        };

        RunOnUIThread([&]()
        {
            OverlappedPresenter^ op = safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
            op->PreferredMinimumWidth = ref new Platform::Box<int>(70);
            op->PreferredMinimumHeight = ref new Platform::Box<int>(80);
            op->PreferredMaximumWidth = ref new Platform::Box<int>(1500);
            op->PreferredMaximumHeight = ref new Platform::Box<int>(1400);
            window1->MinWidth = minWidth;
            window1->MinHeight = minHeight;
            window1->MaxWidth = maxWidth;
            window1->MaxHeight = maxHeight;
            verifyConvertedConstraints();

            replacement = OverlappedPresenter::Create();
            VERIFY_IS_TRUE(window1->AppWindow->Presenter != replacement);
            window1->AppWindow->SetPresenter(replacement);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(window1->AppWindow->Presenter == replacement);
            verifyConvertedConstraints();

            window1->MinWidth = 0.0;
            window1->MinHeight = 0.0;
            window1->MaxWidth = std::numeric_limits<double>::infinity();
            window1->MaxHeight = std::numeric_limits<double>::infinity();
            VERIFY_IS_NULL(replacement->PreferredMinimumWidth);
            VERIFY_IS_NULL(replacement->PreferredMinimumHeight);
            VERIFY_IS_NULL(replacement->PreferredMaximumWidth);
            VERIFY_IS_NULL(replacement->PreferredMaximumHeight);
        });

        auto markConstraints = [](OverlappedPresenter^ op)
        {
            op->PreferredMinimumWidth = ref new Platform::Box<int>(50);
            op->PreferredMinimumHeight = ref new Platform::Box<int>(60);
            op->PreferredMaximumWidth = ref new Platform::Box<int>(4000);
            op->PreferredMaximumHeight = ref new Platform::Box<int>(4100);
        };
        auto verifyMarkers = [&](OverlappedPresenter^ op)
        {
            VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
            VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);
            VERIFY_ARE_EQUAL(50, op->PreferredMinimumWidth->Value);
            VERIFY_ARE_EQUAL(60, op->PreferredMinimumHeight->Value);
            VERIFY_ARE_EQUAL(4000, op->PreferredMaximumWidth->Value);
            VERIFY_ARE_EQUAL(4100, op->PreferredMaximumHeight->Value);
            VERIFY_ARE_EQUAL(0.0, window1->MinWidth);
            VERIFY_ARE_EQUAL(0.0, window1->MinHeight);
            VERIFY_IS_TRUE(std::isinf(window1->MaxWidth));
            VERIFY_IS_TRUE(std::isinf(window1->MaxHeight));
        };

        RunOnUIThread([&]()
        {
            // Once all size constraints are reset, neither a title-bar change nor a new presenter may reclaim them.
            markConstraints(replacement);
            window1->ExtendsContentIntoTitleBar = true;
            verifyMarkers(replacement);
            window1->ExtendsContentIntoTitleBar = false;
            verifyMarkers(replacement);

            replacement = OverlappedPresenter::Create();
            markConstraints(replacement);
            window1->AppWindow->SetPresenter(replacement);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(window1->AppWindow->Presenter == replacement);
            verifyMarkers(replacement);
        });
    }

    void WindowIntegrationTests::MinMaxSizeCloseDuringFullRefresh()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;
        auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
        OverlappedPresenter^ presenter = nullptr;
        bool closedDuringRefresh = false;
        int maximumWidthAfterClose = 0;
        int maximumHeightAfterClose = 0;

        RunOnUIThread([&]()
        {
            window1.Attach(ref new xaml::Window());
            window1->Content = ref new xaml_controls::Grid();
            window1->Width = 400.0;
            window1->Height = 300.0;
            window1->MinWidth = 100.0;
            window1->MinHeight = 100.0;
            window1->MaxWidth = 500.0;
            window1->MaxHeight = 1000.0;
            window1->Activate();
            presenter = safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
            window1->AppWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            window1->MinHeight = 450.0;
            window1->MaxWidth = 900.0;
            sizeChangedRegistration.Attach(window1.get(),
                ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                    [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^ args)
                    {
                        // The full refresh must clear both old maximum size constraints before applying MinHeight.
                        // Close during that resize to verify the refresh does not reapply the maximums afterward.
                        if (!closedDuringRefresh && std::abs(args->Size.Height - 450.0f) <= 2.0f &&
                            !presenter->PreferredMaximumWidth && !presenter->PreferredMaximumHeight)
                        {
                            closedDuringRefresh = true;
                            VERIFY_ARE_EQUAL(450.0, window1->MinHeight);
                            window1->Close();
                            maximumWidthAfterClose = presenter->PreferredMaximumWidth ?
                                presenter->PreferredMaximumWidth->Value : -1;
                            maximumHeightAfterClose = presenter->PreferredMaximumHeight ?
                                presenter->PreferredMaximumHeight->Value : -1;
                        }
                    }));
            window1->AppWindow->SetPresenter(presenter);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(closedDuringRefresh, L"Close must run while a full refresh is applying size constraints.");
            VERIFY_ARE_EQUAL(maximumWidthAfterClose,
                presenter->PreferredMaximumWidth ? presenter->PreferredMaximumWidth->Value : -1);
            VERIFY_ARE_EQUAL(maximumHeightAfterClose,
                presenter->PreferredMaximumHeight ? presenter->PreferredMaximumHeight->Value : -1);
            VERIFY_ARE_EQUAL(450.0, window1->MinHeight);
            VERIFY_ARE_EQUAL(900.0, window1->MaxWidth);
        });
    }

    void WindowIntegrationTests::MinMaxSizeStorageOutsideOverlapped()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        for (const auto kind : { AppWindowPresenterKind::FullScreen, AppWindowPresenterKind::CompactOverlay })
        {
            WindowAutoCloser window1;
            auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
            int sizeChangedCount = 0;
            wf::Rect before{};

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->Width = 400.0;
                window1->Height = 300.0;
                window1->Activate();
                window1->AppWindow->SetPresenter(kind);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(kind, window1->AppWindow->Presenter->Kind);
                before = window1->Bounds;
                sizeChangedRegistration.Attach(window1.get(),
                    ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                        [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^) { ++sizeChangedCount; }));
                window1->MinWidth = 200.25;
                window1->MinHeight = 180.375;
                window1->MaxWidth = 800.5;
                window1->MaxHeight = 700.625;
                VERIFY_ARE_EQUAL(200.25, window1->MinWidth);
                VERIFY_ARE_EQUAL(180.375, window1->MinHeight);
                VERIFY_ARE_EQUAL(800.5, window1->MaxWidth);
                VERIFY_ARE_EQUAL(700.625, window1->MaxHeight);
                VERIFY_ARE_EQUAL(before.Width, window1->Bounds.Width);
                VERIFY_ARE_EQUAL(before.Height, window1->Bounds.Height);
                VERIFY_ARE_EQUAL(0, sizeChangedCount);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(kind, window1->AppWindow->Presenter->Kind);
                VERIFY_ARE_EQUAL(before.Width, window1->Bounds.Width);
                VERIFY_ARE_EQUAL(before.Height, window1->Bounds.Height);
                VERIFY_ARE_EQUAL(0, sizeChangedCount);
            });
        }
    }

    void WindowIntegrationTests::MinMaxSizeSettersInNonRestoredStates()
    {
        using namespace Microsoft::UI::Windowing;

        TestCleanupWrapper cleanup;
        for (const bool maximize : { false, true })
        {
            WindowAutoCloser window1;
            auto sizeChangedRegistration = CreateSafeEventRegistration(xaml::Window, SizeChanged);
            HWND hwnd = nullptr;
            int sizeChangedCount = 0;
            RECT before{};
            int chromeWidth = 0;
            int chromeHeight = 0;
            double scale = 0.0;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->Width = 400.0;
                window1->Height = 300.0;
                window1->Activate();
                hwnd = GetWindowHandle(window1.get());
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                RECT outer{};
                RECT client{};
                VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &outer));
                VERIFY_IS_TRUE(!!::GetClientRect(hwnd, &client));
                chromeWidth = (outer.right - outer.left) - (client.right - client.left);
                chromeHeight = (outer.bottom - outer.top) - (client.bottom - client.top);
                scale = static_cast<double>(::GetDpiForWindow(hwnd)) / USER_DEFAULT_SCREEN_DPI;
                ::ShowWindow(hwnd, maximize ? SW_MAXIMIZE : SW_MINIMIZE);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(maximize ? !!::IsZoomed(hwnd) : !!::IsIconic(hwnd));
                VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &before));
                sizeChangedRegistration.Attach(window1.get(),
                    ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(
                        [&](Platform::Object^, xaml::WindowSizeChangedEventArgs^) { ++sizeChangedCount; }));
                window1->MinWidth = 240.0;
                window1->MinHeight = 180.0;
                window1->MaxWidth = 500.0;
                window1->MaxHeight = 450.0;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(maximize ? !!::IsZoomed(hwnd) : !!::IsIconic(hwnd));
                OverlappedPresenter^ op = safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
                VERIFY_IS_NOT_NULL(op->PreferredMinimumWidth);
                VERIFY_IS_NOT_NULL(op->PreferredMinimumHeight);
                VERIFY_IS_NOT_NULL(op->PreferredMaximumWidth);
                VERIFY_IS_NOT_NULL(op->PreferredMaximumHeight);
                VERIFY_IS_TRUE(std::abs(op->PreferredMinimumWidth->Value - (240.0 * scale + chromeWidth)) <= 1.0);
                VERIFY_IS_TRUE(std::abs(op->PreferredMinimumHeight->Value - (180.0 * scale + chromeHeight)) <= 1.0);
                VERIFY_IS_TRUE(std::abs(op->PreferredMaximumWidth->Value - (500.0 * scale + chromeWidth)) <= 1.0);
                VERIFY_IS_TRUE(std::abs(op->PreferredMaximumHeight->Value - (450.0 * scale + chromeHeight)) <= 1.0);
                VERIFY_ARE_EQUAL(240.0, window1->MinWidth);
                VERIFY_ARE_EQUAL(180.0, window1->MinHeight);
                VERIFY_ARE_EQUAL(500.0, window1->MaxWidth);
                VERIFY_ARE_EQUAL(450.0, window1->MaxHeight);
                RECT after{};
                VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &after));
                if (maximize)
                {
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(after.right - after.left, op->PreferredMinimumWidth->Value - 4);
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(after.bottom - after.top, op->PreferredMinimumHeight->Value - 4);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(after.right - after.left, op->PreferredMaximumWidth->Value + 4);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(after.bottom - after.top, op->PreferredMaximumHeight->Value + 4);
                    VERIFY_IS_GREATER_THAN(sizeChangedCount, 0);
                }
                else
                {
                    VERIFY_IS_TRUE(!!::EqualRect(&before, &after));
                    VERIFY_ARE_EQUAL(0, sizeChangedCount);
                }
            });
        }
    }

    void WindowIntegrationTests::TransparentBackgroundGetSet()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;
        xaml::Window^ window = nullptr;
        auto closeWindow = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                if (window != nullptr)
                {
                    window->Close();
                    window = nullptr;
                }
            });
        });

        const auto getHResult = [](const std::function<void()>& action) -> HRESULT
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        };

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' HasTransparentBackground='True'>"
                L"  <Grid/>"
                L"</Window>")));
            VERIFY_IS_TRUE(window1->HasTransparentBackground);
            window1->HasTransparentBackground = false;
            VERIFY_IS_FALSE(window1->HasTransparentBackground);

            window = ref new xaml::Window();
            VERIFY_IS_FALSE(window->HasTransparentBackground);
            window->HasTransparentBackground = true;
            VERIFY_IS_TRUE(window->HasTransparentBackground);
        });

        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, getHResult([&]() { (void)window->HasTransparentBackground; }));
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, getHResult([&]() { window->HasTransparentBackground = false; }));

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A closed window keeps the value, and it can still be changed.");
            window->Close();
            VERIFY_IS_TRUE(window->HasTransparentBackground);
            window->HasTransparentBackground = false;
            VERIFY_IS_FALSE(window->HasTransparentBackground);
            window->HasTransparentBackground = true;
            VERIFY_IS_TRUE(window->HasTransparentBackground);
            window = nullptr;
        });
    }

    void WindowIntegrationTests::TransparentBackgroundResourceInMarkup()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;
        xaml::ResourceDictionary^ markupResources;
        auto removeResources = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                auto resources = xaml::Application::Current->Resources;
                unsigned int index = 0;
                if (markupResources && resources->MergedDictionaries->IndexOf(markupResources, &index))
                {
                    resources->MergedDictionaries->RemoveAt(index);
                }
                for (auto key : { L"TransparentWindowBoolean", L"TransparentWindowBrush" })
                {
                    auto boxedKey = ref new Platform::String(key);
                    if (resources->HasKey(boxedKey))
                    {
                        resources->Remove(boxedKey);
                    }
                }
            });
        });

        RunOnUIThread([&]()
        {
            auto resources = xaml::Application::Current->Resources;
            resources->Insert(L"TransparentWindowBoolean", true);
            resources->Insert(L"TransparentWindowBrush", ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red));

            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"  HasTransparentBackground='{StaticResource TransparentWindowBoolean}'/>")));
            VERIFY_IS_TRUE(window1->HasTransparentBackground);

            LOG_OUTPUT(L"A Boolean declared in markup reaches the property as an object rather than a bool.");
            markupResources = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <x:Boolean x:Key='TransparentWindowMarkupTrue'>True</x:Boolean>"
                L"  <x:Boolean x:Key='TransparentWindowMarkupFalse'>False</x:Boolean>"
                L"</ResourceDictionary>"));
            resources->MergedDictionaries->Append(markupResources);

            for (auto extension : { L"StaticResource", L"ThemeResource" })
            {
                for (const bool expected : { true, false })
                {
                    auto markup = ref new Platform::String(L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                        L"  HasTransparentBackground='{") + ref new Platform::String(extension) +
                        (expected ? L" TransparentWindowMarkupTrue}'/>" : L" TransparentWindowMarkupFalse}'/>");
                    LOG_OUTPUT(L"%s", markup->Data());

                    WindowAutoCloser window;
                    window.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(markup)));
                    VERIFY_ARE_EQUAL(expected, window->HasTransparentBackground);
                }
            }

            LOG_OUTPUT(L"A resource of the wrong type is an error, not false.");
            HRESULT hr = S_OK;
            try
            {
                auto window = safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                    L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L"  HasTransparentBackground='{StaticResource TransparentWindowBrush}'/>"));
                window->Close();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
                LOG_OUTPUT(L"Load failed: 0x%08X %s", hr, e->Message->Data());
            }
            VERIFY_FAILED(hr);
        });
    }

    void WindowIntegrationTests::TransparentBackgroundClearsWindowSurface()
    {
        TestCleanupWrapper cleanup;
        const DWORD transparent = 0x00000000;
        const DWORD rgbMask = 0x00FFFFFF; // GDI doesn't define the alpha it leaves behind for an opaque fill.
        const DWORD lightBackground = 0x00FFFFFF;

        for (const bool setBeforeActivation : { true, false })
        {
            LOG_OUTPUT(L"Set before activation: %d", setBeforeActivation);
            WindowAutoCloser window1;
            HWND hwnd = nullptr;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                auto content = ref new xaml_controls::Grid();
                content->RequestedTheme = xaml::ElementTheme::Light;
                window1->Content = content;
                window1->HasTransparentBackground = setBeforeActivation;
                window1->Activate();
                hwnd = GetWindowHandle(window1.get());
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (!setBeforeActivation)
                {
                    VERIFY_ARE_EQUAL(lightBackground, GetClientSurfacePixel(hwnd) & rgbMask);
                    window1->HasTransparentBackground = true;
                }
                VERIFY_ARE_EQUAL(transparent, GetClientSurfacePixel(hwnd));

                for (int i = 0; i < 3; i++)
                {
                    window1->HasTransparentBackground = false;
                    VERIFY_ARE_EQUAL(lightBackground, GetClientSurfacePixel(hwnd) & rgbMask);
                    window1->HasTransparentBackground = true;
                    VERIFY_ARE_EQUAL(transparent, GetClientSurfacePixel(hwnd));
                }

                LOG_OUTPUT(L"Resizing and changing the theme must not bring the themed fill back.");
                RECT windowRect{};
                VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &windowRect));
                VERIFY_IS_TRUE(!!::SetWindowPos(hwnd, nullptr, 0, 0, windowRect.right - windowRect.left + 100,
                    windowRect.bottom - windowRect.top + 50, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
                safe_cast<xaml::FrameworkElement^>(window1->Content)->RequestedTheme = xaml::ElementTheme::Dark;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(transparent, GetClientSurfacePixel(hwnd));
            });
        }
    }

    void WindowIntegrationTests::TransparentBackgroundShowsWindowBehind()
    {
        TestCleanupWrapper cleanup;
        TransparentWindow::VerifyShowsWindowBehind(TransparentWindow::CheckSystemBackdrop::Yes);
    }

    void WindowIntegrationTests::TransparentBackgroundPreservesWindowFrame()
    {
        TestCleanupWrapper cleanup;

        struct FrameState
        {
            LONG_PTR style;
            LONG_PTR exStyle;
            RECT window;
            RECT client;
            LRESULT leftEdge;
            LRESULT bottomRightCorner;
            bool hasBorder;
            bool hasTitleBar;
            bool isResizable;
        };

        const std::pair<bool, bool> frames[] = { { true, true }, { true, false }, { false, false } };
        for (const auto& [hasBorder, hasTitleBar] : frames)
        {
            for (const bool isResizable : { true, false })
            {
                for (const bool maximize : { false, true })
                {
                    LOG_OUTPUT(L"Border: %d, title bar: %d, resizable: %d, maximized: %d", hasBorder, hasTitleBar, isResizable, maximize);
                    WindowAutoCloser window1;
                    HWND hwnd = nullptr;
                    const bool border = hasBorder;
                    const bool titleBar = hasTitleBar;

                    RunOnUIThread([&]()
                    {
                        window1.Attach(ref new xaml::Window());
                        window1->Content = ref new xaml_controls::Grid();
                        auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window1->AppWindow->Presenter);
                        presenter->SetBorderAndTitleBar(border, titleBar);
                        presenter->IsResizable = isResizable;
                        window1->Activate();
                        if (maximize)
                        {
                            presenter->Maximize();
                        }
                        hwnd = GetWindowHandle(window1.get());
                    });
                    TestServices::WindowHelper->WaitForIdle();

                    const auto getState = [&]()
                    {
                        FrameState state{};
                        RunOnUIThread([&]()
                        {
                            state.style = ::GetWindowLongPtrW(hwnd, GWL_STYLE);
                            state.exStyle = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
                            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &state.window));
                            VERIFY_IS_TRUE(!!::GetClientRect(hwnd, &state.client));
                            state.leftEdge = ::SendMessageW(hwnd, WM_NCHITTEST, 0,
                                MAKELPARAM(state.window.left + 1, (state.window.top + state.window.bottom) / 2));
                            state.bottomRightCorner = ::SendMessageW(hwnd, WM_NCHITTEST, 0,
                                MAKELPARAM(state.window.right - 2, state.window.bottom - 2));
                            auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window1->AppWindow->Presenter);
                            state.hasBorder = presenter->HasBorder;
                            state.hasTitleBar = presenter->HasTitleBar;
                            state.isResizable = presenter->IsResizable;
                        });
                        return state;
                    };

                    const FrameState before = getState();
                    VERIFY_ARE_EQUAL(border, before.hasBorder);
                    VERIFY_ARE_EQUAL(titleBar, before.hasTitleBar);
                    VERIFY_ARE_EQUAL(isResizable, before.isResizable);
                    if (isResizable && !maximize)
                    {
                        VERIFY_ARE_EQUAL(static_cast<LRESULT>(HTLEFT), before.leftEdge);
                    }

                    for (const bool transparent : { true, false })
                    {
                        RunOnUIThread([&]() { window1->HasTransparentBackground = transparent; });
                        TestServices::WindowHelper->WaitForIdle();

                        const FrameState after = getState();
                        VERIFY_ARE_EQUAL(before.style, after.style);
                        VERIFY_ARE_EQUAL(before.exStyle, after.exStyle);
                        VERIFY_IS_TRUE(!!::EqualRect(&before.window, &after.window));
                        VERIFY_IS_TRUE(!!::EqualRect(&before.client, &after.client));
                        VERIFY_ARE_EQUAL(before.leftEdge, after.leftEdge);
                        VERIFY_ARE_EQUAL(before.bottomRightCorner, after.bottomRightCorner);
                        VERIFY_ARE_EQUAL(before.hasBorder, after.hasBorder);
                        VERIFY_ARE_EQUAL(before.hasTitleBar, after.hasTitleBar);
                        VERIFY_ARE_EQUAL(before.isResizable, after.isResizable);
                    }
                }
            }
        }
    }

    void WindowIntegrationTests::TransparentBackgroundHidesFrameOnlyWithoutBorder()
    {
        TestCleanupWrapper cleanup;

        for (const bool removeBorderFirst : { true, false })
        {
            LOG_OUTPUT(L"Border removed before the property is set: %d", removeBorderFirst);
            WindowAutoCloser window1;
            HWND hwnd = nullptr;

            const auto setFrame = [&](bool hasBorder, bool hasTitleBar)
            {
                RunOnUIThread([&]()
                {
                    safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window1->AppWindow->Presenter)->SetBorderAndTitleBar(hasBorder, hasTitleBar);
                });
                TestServices::WindowHelper->WaitForIdle();
            };
            const auto setTransparent = [&](bool value)
            {
                RunOnUIThread([&]() { window1->HasTransparentBackground = value; });
                TestServices::WindowHelper->WaitForIdle();
            };

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                window1->Activate();
                hwnd = GetWindowHandle(window1.get());
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd));

            if (removeBorderFirst)
            {
                setFrame(false, false);
                VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd), L"An opaque window is not affected");
                setTransparent(true);
            }
            else
            {
                setTransparent(true);
                VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd), L"A window with a border keeps its frame");
                setFrame(false, false);
            }
            VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
            RunOnUIThread([&]() { VerifyFrameIsTransparent(hwnd); });

            LOG_OUTPUT(L"Activation changes must not repaint the frame.");
            RunOnUIThread([&]()
            {
                ::SendMessageW(hwnd, WM_NCACTIVATE, FALSE, 0);
                ::SendMessageW(hwnd, WM_NCACTIVATE, TRUE, 0);
            });
            RunOnUIThread([&]() { VerifyFrameIsTransparent(hwnd); });

            setFrame(true, false);
            VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd), L"A border without a title bar is still a frame");
            setFrame(false, false);
            VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
            setFrame(true, true);
            VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd), L"The frame comes back with the border");
            setFrame(false, false);
            VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
            setTransparent(false);
            VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd), L"The frame comes back when the window becomes opaque");
        }
    }
    void WindowIntegrationTests::TransparentBackgroundPreservesFramePolicy()
    {
        TestCleanupWrapper cleanup;
        using Microsoft::UI::Windowing::AppWindowPresenterKind;
        using Microsoft::UI::Windowing::OverlappedPresenter;

        WindowAutoCloser window1;
        HWND hwnd = nullptr;
        const auto run = [&](const std::function<void()>& action)
        {
            RunOnUIThread(action);
            TestServices::WindowHelper->WaitForIdle();
        };
        const auto setBorder = [&](bool hasBorder)
        {
            run([&]() { safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter)->SetBorderAndTitleBar(hasBorder, hasBorder); });
        };
        const auto setTransparent = [&](bool value) { run([&]() { window1->HasTransparentBackground = value; }); };

        run([&]()
        {
            window1.Attach(ref new xaml::Window());
            window1->Content = ref new xaml_controls::Grid();
            window1->Activate();
            hwnd = GetWindowHandle(window1.get());
        });
        setBorder(false);

        LOG_OUTPUT(L"Frame rendering that the app turned off stays off, and the window is still fully transparent.");
        SetDwmFramePolicy(hwnd, DWMNCRP_DISABLED);
        for (int i = 0; i < 3; i++)
        {
            setTransparent(true);
            VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
            run([&]()
            {
                ::SendMessageW(hwnd, WM_NCACTIVATE, FALSE, 0);
                ::SendMessageW(hwnd, WM_NCACTIVATE, TRUE, 0);
                VerifyFrameIsTransparent(hwnd);
            });
            setTransparent(false);
            VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
        }

        LOG_OUTPUT(L"The same is true when the border comes and goes while the window is transparent.");
        setTransparent(true);
        setBorder(true);
        VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
        setBorder(false);
        VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
        run([&]() { VerifyFrameIsTransparent(hwnd); });
        setTransparent(false);
        VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));

        LOG_OUTPUT(L"A full-screen window has no frame to hide. The frame still has to be hidden after leaving full screen.");
        SetDwmFramePolicy(hwnd, DWMNCRP_USEWINDOWSTYLE);
        VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd));
        OverlappedPresenter^ overlapped = nullptr;
        run([&]()
        {
            overlapped = safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter);
            window1->AppWindow->SetPresenter(AppWindowPresenterKind::FullScreen);
        });
        setTransparent(true);
        run([&]() { window1->AppWindow->SetPresenter(overlapped); });
        VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
        run([&]() { VerifyFrameIsTransparent(hwnd); overlapped = nullptr; });
        setTransparent(false);
        VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd));

        LOG_OUTPUT(L"WinUI owns the policy while the window is transparent, so changes made then don't outlast it.");
        for (const auto policy : { DWMNCRP_DISABLED, DWMNCRP_ENABLED })
        {
            setTransparent(true);
            SetDwmFramePolicy(hwnd, policy);
            setTransparent(false);
            VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd));
        }
    }

    void WindowIntegrationTests::TransparentBackgroundKeepsFrameWithSystemBackdrop()
    {
        TestCleanupWrapper cleanup;
        using Microsoft::UI::Windowing::OverlappedPresenter;

        for (const bool setBackdropFirst : { true, false })
        {
            LOG_OUTPUT(L"Backdrop set before the property: %d", setBackdropFirst);
            WindowAutoCloser window1;
            HWND hwnd = nullptr;
            const auto run = [&](const std::function<void()>& action)
            {
                RunOnUIThread(action);
                TestServices::WindowHelper->WaitForIdle();
            };
            const auto setBackdrop = [&]() { window1->SystemBackdrop = ref new xaml_media::MicaBackdrop(); };
            const auto verifyFrameIsHidden = [&]()
            {
                VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
                VerifyFrameIsTransparent(hwnd);
            };

            run([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                safe_cast<OverlappedPresenter^>(window1->AppWindow->Presenter)->SetBorderAndTitleBar(false, false);
                window1->Activate();
                hwnd = GetWindowHandle(window1.get());
            });

            if (setBackdropFirst)
            {
                run(setBackdrop);
                run([&]() { window1->HasTransparentBackground = true; });
            }
            else
            {
                run([&]() { window1->HasTransparentBackground = true; });
                run(verifyFrameIsHidden);
                run(setBackdrop);
            }
            VERIFY_IS_TRUE(IsDwmFrameRenderingEnabled(hwnd), L"The backdrop covers the desktop, so the frame stays");

            run([&]() { window1->SystemBackdrop = nullptr; });
            run(verifyFrameIsHidden);

            LOG_OUTPUT(L"A message handler can change the backdrop back while the frame is being updated.");
            run([&]()
            {
                auto child = CreateChildWindow(hwnd);
                ScopedMessageAction handler(child.get(), WM_WINDOWPOSCHANGING, [&]() { window1->SystemBackdrop = nullptr; });
                setBackdrop();
                VERIFY_IS_TRUE(handler.HasRun());
                VERIFY_IS_NULL(window1->SystemBackdrop);
            });
            run(verifyFrameIsHidden);

            LOG_OUTPUT(L"Frame rendering that the app turned off stays off.");
            run([&]() { window1->HasTransparentBackground = false; });
            SetDwmFramePolicy(hwnd, DWMNCRP_DISABLED);
            run([&]() { window1->HasTransparentBackground = true; });
            run(setBackdrop);
            VERIFY_IS_FALSE(IsDwmFrameRenderingEnabled(hwnd));
            run([&]() { window1->SystemBackdrop = nullptr; });
            run(verifyFrameIsHidden);

            LOG_OUTPUT(L"A message handler can also close the window.");
            SetDwmFramePolicy(hwnd, DWMNCRP_USEWINDOWSTYLE);
            run([&]()
            {
                window1->HasTransparentBackground = false;
                window1->HasTransparentBackground = true;
                auto child = CreateChildWindow(hwnd);
                ScopedMessageAction handler(child.get(), WM_WINDOWPOSCHANGING, [&]() { window1->Close(); });
                setBackdrop();
                VERIFY_IS_TRUE(handler.HasRun());
                VERIFY_IS_FALSE(!!::IsWindow(hwnd));
            });
        }
    }

    void WindowIntegrationTests::TransparentBackgroundSetWhileChanging()
    {
        TestCleanupWrapper cleanup;

        // Changing the property repaints the window, and then refreshes the position of its child windows.
        for (const bool useChildWindow : { false, true })
        {
            for (const bool value : { true, false })
            {
                LOG_OUTPUT(L"Set to %d and then back by a handler on the %s", value, useChildWindow ? L"child window" : L"window");
                WindowAutoCloser window1;
                RunOnUIThread([&]()
                {
                    window1.Attach(ref new xaml::Window());
                    auto content = ref new xaml_controls::Grid();
                    content->RequestedTheme = xaml::ElementTheme::Light;
                    window1->Content = content;
                    safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window1->AppWindow->Presenter)->SetBorderAndTitleBar(false, false);
                    window1->HasTransparentBackground = !value;
                    window1->Activate();
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    const HWND hwnd = GetWindowHandle(window1.get());
                    auto child = CreateChildWindow(hwnd);
                    ScopedMessageAction handler(useChildWindow ? child.get() : hwnd, useChildWindow ? WM_WINDOWPOSCHANGING : WM_ERASEBKGND,
                        [&]() { window1->HasTransparentBackground = !value; });
                    window1->HasTransparentBackground = value;
                    VERIFY_IS_TRUE(handler.HasRun());
                    VERIFY_ARE_EQUAL(!value, window1->HasTransparentBackground);
                    VERIFY_ARE_EQUAL(value, IsDwmFrameRenderingEnabled(hwnd));
                    VERIFY_ARE_EQUAL(!value, GetClientSurfacePixel(hwnd) == 0);

                    LOG_OUTPUT(L"The frame is only cleared while the window is transparent.");
                    RECT rect{};
                    VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &rect));
                    const int width = rect.right - rect.left;
                    const RECT topRow{ 0, 0, width, 1 };
                    auto windowDC = wil::GetWindowDC(hwnd);
                    wil::unique_hbrush brush(::CreateSolidBrush(RGB(255, 0, 255)));
                    VERIFY_IS_TRUE(!!::FillRect(windowDC.get(), &topRow, brush.get()));
                    ::SendMessageW(hwnd, WM_NCPAINT, 1, 0);
                    VERIFY_ARE_EQUAL(!value, GetWindowSurfacePixel(hwnd, width / 2, 0) == 0);
                });
            }
        }
    }

    void WindowIntegrationTests::TransparentBackgroundWindowClosedWhileChanging()
    {
        TestCleanupWrapper cleanup;

        for (const bool useChildWindow : { false, true })
        {
            LOG_OUTPUT(L"Closed by a handler on the %s", useChildWindow ? L"child window" : L"window");
            WindowAutoCloser window1;
            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                window1->Content = ref new xaml_controls::Grid();
                safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window1->AppWindow->Presenter)->SetBorderAndTitleBar(false, false);
                window1->Activate();
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                const HWND hwnd = GetWindowHandle(window1.get());
                auto child = CreateChildWindow(hwnd);
                ScopedMessageAction handler(useChildWindow ? child.get() : hwnd, useChildWindow ? WM_WINDOWPOSCHANGING : WM_ERASEBKGND,
                    [&]() { window1->Close(); });
                window1->HasTransparentBackground = true;
                VERIFY_IS_TRUE(handler.HasRun());
                VERIFY_IS_FALSE(!!::IsWindow(hwnd));
                VERIFY_IS_TRUE(window1->HasTransparentBackground);
                window1->HasTransparentBackground = false;
                VERIFY_IS_FALSE(window1->HasTransparentBackground);
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }
#endif // MUX_PRERELEASE

void WindowIntegrationTests::ContentSetInMarkupIsReleasedWhenCleared()
    {
        // Regression test for "Window.Content set in .xaml is held alive for the lifetime of the Window".
        //
        // The element tree lives in two places at once: the DXaml (C++/COM) peers and the core
        // (C++, manually ref-counted) objects.  The bug only leaked the core side: the parser set the
        // private Window_Content DP on the core CWindow, which took a native ref on the markup root and
        // was never dropped for the Window's lifetime - even after the app set Window.Content to null.
        //
        // Strategy (see PR discussion): compare how many core objects stay alive after Window.Content is
        // cleared, for a baseline markup tree vs a loaded one, while keeping every Window alive the whole
        // time.  The delta isolates the memory held by the tree itself.  Core object counts come from the
        // existing allocation counters (GetAllocationCount / GetDeallocationCount).  With the fix the
        // cleared tree is released, so the delta is tiny; without it, nearly the whole loaded tree lingers.
        TestCleanupWrapper cleanup;

        const int windowCount = 4;

        auto makeMarkup = [](int elementCount) -> Platform::String^
        {
            // Must be a <Window> at the root: the tree is loaded via XamlReader::Load and cast to
            // xaml::Window, and only a Window sets the private Window_Content DP that this test exercises.
            std::wstring markup = L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                                  L"<Grid>";
            for (int i = 0; i < elementCount; ++i)
            {
                // Anonymous (no x:Name) elements so the cost is dominated by the tree itself and the
                // core objects are held only by native refs, not by test-side managed references.
                markup += L"<Border><TextBlock Text='x'/></Border>";
            }
            markup += L"</Grid></Window>";
            return ref new Platform::String(markup.c_str());
        };

        Platform::String^ baselineMarkup = makeMarkup(0);
        Platform::String^ loadedMarkup = makeMarkup(400);

        struct AllocMetrics
        {
            INT64 outstanding; // core objects still alive after Content was cleared
            INT64 footprint;   // core objects allocated while building the windows' content
        };

        // Windows are kept alive here for the whole test so that we are measuring content lifetime,
        // not Window lifetime.  They are closed by the vector's destructor at the end of the test.
        std::vector<std::shared_ptr<WindowAutoCloser>> keepAlive;

        auto measure = [&](Platform::String^ markup) -> AllocMetrics
        {
            TestServices::WindowHelper->WaitForIdle();

            const UINT64 initialAllocCount = TestServices::WindowHelper->GetAllocationCount();
            const UINT64 initialDeallocCount = TestServices::WindowHelper->GetDeallocationCount();

            std::vector<std::shared_ptr<WindowAutoCloser>> windows;
            for (int i = 0; i < windowCount; ++i)
            {
                auto closer = std::make_shared<WindowAutoCloser>();
                RunOnUIThread([&]()
                {
                    closer->Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(markup)));
                    (*closer)->Activate();
                });
                windows.push_back(closer);
            }
            TestServices::WindowHelper->WaitForIdle();

            const UINT64 createdAllocCount = TestServices::WindowHelper->GetAllocationCount();
            const INT64 footprint = static_cast<INT64>(createdAllocCount - initialAllocCount);

            // Clear each Window's content but keep the Window itself alive.
            for (auto& closer : windows)
            {
                RunOnUIThread([&]()
                {
                    // The markup really did load a content tree, so clearing it exercises the bug.
                    auto content = (*closer)->Content;
                    VERIFY_IS_NOT_NULL(content);
                    (*closer)->Content = nullptr;
                });
            }
            TestServices::WindowHelper->WaitForIdle();
            // A second idle pass lets any deferred unload/release work drain.
            TestServices::WindowHelper->WaitForIdle();

            const UINT64 afterAllocCount = TestServices::WindowHelper->GetAllocationCount();
            const UINT64 afterDeallocCount = TestServices::WindowHelper->GetDeallocationCount();
            const INT64 outstanding =
                static_cast<INT64>(afterAllocCount - initialAllocCount) -
                static_cast<INT64>(afterDeallocCount - initialDeallocCount);

            keepAlive.insert(keepAlive.end(), windows.begin(), windows.end());
            return { outstanding, footprint };
        };

        const AllocMetrics baseline = measure(baselineMarkup);
        const AllocMetrics loaded = measure(loadedMarkup);

        // Isolate the loaded tree: subtract the baseline windows' cost, which covers the fixed
        // per-Window overhead shared by both phases.
        const INT64 treeFootprint = loaded.footprint - baseline.footprint;
        const INT64 heldByTrees = loaded.outstanding - baseline.outstanding;

        LOG_OUTPUT(L"windowCount:                  %d", windowCount);
        LOG_OUTPUT(L"baseline: footprint=%lld outstanding=%lld", baseline.footprint, baseline.outstanding);
        LOG_OUTPUT(L"loaded:   footprint=%lld outstanding=%lld", loaded.footprint, loaded.outstanding);
        LOG_OUTPUT(L"loaded tree core allocations:      %lld", treeFootprint);
        LOG_OUTPUT(L"loaded tree still held after clear: %lld", heldByTrees);

#ifdef DBG
        // Sanity check: the loaded markup really did allocate a substantial number of core objects, so the
        // comparison below is meaningful (in free builds the counters return 0 and this is skipped).
        VERIFY_IS_GREATER_THAN(treeFootprint, static_cast<INT64>(windowCount) * 400);

        // With the fix, clearing Window.Content releases the markup-loaded tree, so only a small fraction
        // of the tree's core objects remain outstanding.  Without the fix, nearly the entire tree is still
        // held by the core CWindow's Content DP.
        VERIFY_IS_LESS_THAN(heldByTrees, treeFootprint / 10);
#else
        LOG_OUTPUT(L"Skipping allocation count verification in free build because we don't count allocations in free.");
#endif
    }

    void WindowIntegrationTests::SetTitleBarBeforeLoadedWithNonZeroSize()
    {
        // Regression test for GitHub issue #11352: calling SetTitleBar in the Window constructor with a
        // Rectangle crashed the app. A Rectangle with Width/Height reports a non-zero ActualWidth/ActualHeight
        // before it is in the live tree, so SetTitleBar went past the "size is 0" skip and tried to compute the
        // drag region of an element that isn't in the tree yet. A Grid reports 0 until layout and didn't crash.
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;
        xaml_shapes::Rectangle^ titleBar = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, Loaded);

        RunOnUIThread([&]()
        {
            window1.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Grid>"
                L"    <Rectangle x:Name='Bar' Width='500' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top' Fill='Red'/>"
                L"    <TextBox HorizontalAlignment='Center' VerticalAlignment='Center' Width='200'/>"
                L"  </Grid>"
                L"</Window>")));

            titleBar = safe_cast<xaml_shapes::Rectangle^>(safe_cast<xaml::FrameworkElement^>(window1->Content)->FindName(L"Bar"));
            VERIFY_IS_NOT_NULL(titleBar);
            loadedRegistration.Attach(titleBar, ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                loadedEvent->Set();
            }));

            // Same state as a Window constructor: not loaded, but already reporting a non-zero size.
            VERIFY_IS_FALSE(titleBar->IsLoaded);
            LOG_OUTPUT(L"Before SetTitleBar: ActualWidth=%f ActualHeight=%f", titleBar->ActualWidth, titleBar->ActualHeight);
            VERIFY_ARE_EQUAL(500.0, titleBar->ActualWidth);
            VERIFY_ARE_EQUAL(500.0, titleBar->ActualHeight);

            window1->ExtendsContentIntoTitleBar = true;
            LOG_OUTPUT(L"Calling SetTitleBar on the not-yet-loaded Rectangle. Before the fix, this crashes the process.");
            window1->SetTitleBar(titleBar);
            LOG_OUTPUT(L"SetTitleBar returned.");

            window1->Activate();
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(titleBar->IsLoaded);
            VERIFY_IS_TRUE(window1->AppWindow->IsVisible);

            // Once the Rectangle is laid out, the window's caption (drag) region should cover it.
            const double scale = titleBar->XamlRoot->RasterizationScale;
            const wf::Rect bounds = titleBar->TransformToVisual(nullptr)->TransformBounds(
                wf::Rect(0, 0, static_cast<float>(titleBar->ActualWidth), static_cast<float>(titleBar->ActualHeight)));
            const int expectedX = static_cast<int>(std::round(bounds.X * scale));
            const int expectedY = static_cast<int>(std::round(bounds.Y * scale));
            const int expectedWidth = static_cast<int>(std::round(bounds.Width * scale));
            const int expectedHeight = static_cast<int>(std::round(bounds.Height * scale));
            LOG_OUTPUT(L"Expected caption rect: (%d, %d, %d, %d), scale=%f", expectedX, expectedY, expectedWidth, expectedHeight, scale);

            auto nonClientSource = Microsoft::UI::Input::InputNonClientPointerSource::GetForWindowId(window1->AppWindow->Id);
            auto captionRects = nonClientSource->GetRegionRects(Microsoft::UI::Input::NonClientRegionKind::Caption);

            bool found = false;
            for (const auto& rect : captionRects)
            {
                LOG_OUTPUT(L"Caption rect: (%d, %d, %d, %d)", rect.X, rect.Y, rect.Width, rect.Height);
                if (std::abs(rect.X - expectedX) <= 1 &&
                    std::abs(rect.Y - expectedY) <= 1 &&
                    std::abs(rect.Width - expectedWidth) <= 1 &&
                    std::abs(rect.Height - expectedHeight) <= 1)
                {
                    found = true;
                }
            }
            VERIFY_IS_TRUE(found);

            // Swapping from a live title bar to another sized element that isn't in the tree used to crash
            // the same way. It should now clear the old drag region without crashing.
            auto detachedBar = ref new xaml_shapes::Rectangle();
            detachedBar->Width = 300;
            detachedBar->Height = 300;
            VERIFY_IS_FALSE(detachedBar->IsLoaded);
            LOG_OUTPUT(L"Calling SetTitleBar on a sized Rectangle that isn't in the tree.");
            window1->SetTitleBar(detachedBar);
            LOG_OUTPUT(L"SetTitleBar returned.");

            captionRects = nonClientSource->GetRegionRects(Microsoft::UI::Input::NonClientRegionKind::Caption);
            for (const auto& rect : captionRects)
            {
                LOG_OUTPUT(L"Caption rect after swap: (%d, %d, %d, %d)", rect.X, rect.Y, rect.Width, rect.Height);
                VERIFY_IS_FALSE(std::abs(rect.Width - expectedWidth) <= 1 && std::abs(rect.Height - expectedHeight) <= 1);
            }

            window1->SetTitleBar(nullptr);
        });
    }

    void WindowIntegrationTests::VerifyPageContentFollowsWindowClientResize()
    {
        TestCleanupWrapper cleanup;

        WindowAutoCloser window1;
        xaml_controls::Page^ page = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { page = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the page failed.");
            }
        });

        struct Sizes
        {
            int clientWidth = 0;
            int clientHeight = 0;
            wf::Rect bounds = {};
            double pageWidth = 0;
            double pageHeight = 0;
        };
        auto readSizes = [&]()
        {
            Sizes sizes;
            RunOnUIThread([&]()
            {
                const auto client = window1->AppWindow->ClientSize;
                sizes.clientWidth = client.Width;
                sizes.clientHeight = client.Height;
                sizes.bounds = window1->Bounds;
                sizes.pageWidth = page->ActualWidth;
                sizes.pageHeight = page->ActualHeight;
            });
            return sizes;
        };
        const double tolerance = 0.5;
        // Resizes the client area and waits (bounded) until the window reports the requested client size and the page has
        // been laid out to the window's bounds. Returns false (and logs Skipped) when the OS does not apply the size.
        auto resizeAndWait = [&](int width, int height, Sizes* result)
        {
            RunOnUIThread([&]() { window1->AppWindow->ResizeClient({ width, height }); });
            Sizes sizes;
            for (int attempt = 0; attempt < 30; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                sizes = readSizes();
                if (sizes.clientWidth == width && sizes.clientHeight == height &&
                    std::abs(sizes.pageWidth - sizes.bounds.Width) < tolerance && std::abs(sizes.pageHeight - sizes.bounds.Height) < tolerance)
                {
                    break;
                }
                Sleep(100);
            }
            LOG_OUTPUT(L"Client %d x %d (requested %d x %d), window bounds %.1f x %.1f, page %.1f x %.1f",
                sizes.clientWidth, sizes.clientHeight, width, height, sizes.bounds.Width, sizes.bounds.Height, sizes.pageWidth, sizes.pageHeight);
            *result = sizes;
            if (sizes.clientWidth != width || sizes.clientHeight != height)
            {
                LOG_OUTPUT(L"The window did not get the requested client size on this machine; skipping.");
                WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
                return false;
            }
            return true;
        };

        // A Page that fills its window tracks the window's layout bounds.
        RunOnUIThread([&]()
        {
            window1.Attach(ref new xaml::Window());
            page = ref new xaml_controls::Page();
            page->Content = ref new xaml_controls::Grid();
            window1->Content = page;
            window1->Activate();
        });

        Sizes before;
        if (!resizeAndWait(500, 400, &before))
        {
            return;
        }
        VERIFY_IS_LESS_THAN(std::abs(before.pageWidth - before.bounds.Width), tolerance);
        VERIFY_IS_LESS_THAN(std::abs(before.pageHeight - before.bounds.Height), tolerance);

        // Resize the window from outside XAML, as a user or AppWindow caller would: the page follows the new size.
        Sizes after;
        if (!resizeAndWait(640, 300, &after))
        {
            return;
        }
        VERIFY_IS_GREATER_THAN(after.bounds.Width, before.bounds.Width);
        VERIFY_IS_LESS_THAN(after.bounds.Height, before.bounds.Height);
        VERIFY_IS_LESS_THAN(std::abs(after.pageWidth - after.bounds.Width), tolerance);
        VERIFY_IS_LESS_THAN(std::abs(after.pageHeight - after.bounds.Height), tolerance);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Window
