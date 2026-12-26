// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#ifdef MUX_PRERELEASE

#include <algorithm>
#include <commctrl.h>
#include <dwmapi.h>
#include <functional>
#include <utility>
#include <vector>
#include <microsoft.ui.xaml.window.h> // for IWindowNative
#include <wrl.h>
#include <WindowAutoCloser.h>
#include <XamlTailored.h>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common { namespace TransparentWindow {

// Copies what is on screen, after DWM has composited every window. Returns an empty vector if the desktop can't be
// captured, which happens when the session is locked or a remote session is disconnected or minimized.
inline std::vector<COLORREF> TryCaptureScreen(const RECT& rect)
{
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    auto screenDC = wil::GetDC(nullptr);
    wil::unique_hdc memoryDC(::CreateCompatibleDC(screenDC.get()));
    BITMAPINFO bitmapInfo{};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    wil::unique_hbitmap bitmap(::CreateDIBSection(screenDC.get(), &bitmapInfo, DIB_RGB_COLORS, &pixels, nullptr, 0));
    if (!memoryDC || !bitmap || !pixels)
    {
        return {};
    }

    auto selectBitmap = wil::SelectObject(memoryDC.get(), bitmap.get());
    if (!::BitBlt(memoryDC.get(), 0, 0, width, height, screenDC.get(), rect.left, rect.top, SRCCOPY | CAPTUREBLT))
    {
        return {};
    }
    ::GdiFlush();

    std::vector<COLORREF> colors(static_cast<size_t>(width) * height);
    for (size_t i = 0; i < colors.size(); i++)
    {
        const DWORD pixel = static_cast<const DWORD*>(pixels)[i];
        colors[i] = RGB((pixel >> 16) & 0xFF, (pixel >> 8) & 0xFF, pixel & 0xFF);
    }
    return colors;
}

inline bool AreColorsClose(COLORREF a, COLORREF b)
{
    const int tolerance = 3;
    return std::abs(GetRValue(a) - GetRValue(b)) <= tolerance &&
        std::abs(GetGValue(a) - GetGValue(b)) <= tolerance &&
        std::abs(GetBValue(a) - GetBValue(b)) <= tolerance;
}

enum class CheckSystemBackdrop { No, Yes };

// Checks real screen pixels: a solid window has to show through Window.HasTransparentBackground, with and without a border,
// whether the property is set before or after the window is shown. Reports Blocked if the screen can't be checked.
inline void VerifyShowsWindowBehind(CheckSystemBackdrop checkSystemBackdrop)
{
    using namespace test_infra;

    const COLORREF behindColor = RGB(200, 60, 140);
    const COLORREF markerColor = RGB(0, 160, 0);
    const RECT behindRect{ 40, 40, 640, 540 };

    // The solid window that has to show through.
    wil::unique_hbrush behindBrush(::CreateSolidBrush(behindColor));
    HWND behind = nullptr;
    RunOnUIThread([&]()
    {
        behind = ::CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", nullptr, WS_POPUP | WS_VISIBLE,
            behindRect.left, behindRect.top, behindRect.right - behindRect.left, behindRect.bottom - behindRect.top,
            nullptr, nullptr, nullptr, nullptr);
        VERIFY_IS_TRUE(behind != nullptr);
        VERIFY_IS_TRUE(!!::SetWindowSubclass(behind,
            [](HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR brush) -> LRESULT
            {
                if (message == WM_PAINT)
                {
                    PAINTSTRUCT paint{};
                    const HDC hdc = ::BeginPaint(hwnd, &paint);
                    ::FillRect(hdc, &paint.rcPaint, reinterpret_cast<HBRUSH>(brush));
                    ::EndPaint(hwnd, &paint);
                    return 0;
                }
                return ::DefSubclassProc(hwnd, message, wParam, lParam);
            }, 1, reinterpret_cast<DWORD_PTR>(behindBrush.get())));
        ::InvalidateRect(behind, nullptr, TRUE);
    });
    auto destroyBehind = wil::scope_exit([&]() { RunOnUIThread([&]() { ::DestroyWindow(behind); }); });

    // Composition is asynchronous, so poll until the screen has the expected content.
    bool captureFailed = false;
    const auto waitForScreen = [&](const RECT& rect, const std::function<bool(const std::vector<COLORREF>&)>& isExpected)
    {
        for (int attempt = 0; attempt < 50; attempt++)
        {
            ::DwmFlush();
            const auto colors = TryCaptureScreen(rect);
            captureFailed = colors.empty();
            if (!captureFailed && isExpected(colors))
            {
                return true;
            }
            ::Sleep(100);
        }
        return false;
    };
    const auto countColor = [](const std::vector<COLORREF>& colors, COLORREF color)
    {
        return static_cast<size_t>(std::count_if(colors.begin(), colors.end(), [&](COLORREF c) { return AreColorsClose(c, color); }));
    };

    TestServices::WindowHelper->WaitForIdle();
    if (!waitForScreen(behindRect, [&](const auto& colors) { return countColor(colors, behindColor) == colors.size(); }))
    {
        WEX::Logging::Log::Result(WEX::Logging::TestResults::Blocked,
            captureFailed ? L"The desktop can't be captured, so transparency can't be checked." :
            L"Something covers the solid window, so transparency can't be checked.");
        return;
    }

    for (const bool hasBorder : { true, false })
    {
        for (const bool setBeforeActivation : { true, false })
        {
            LOG_OUTPUT(L"Border: %d, set before activation: %d", hasBorder, setBeforeActivation);
            WindowAutoCloser window1;
            HWND hwnd = nullptr;

            RunOnUIThread([&]()
            {
                window1.Attach(ref new xaml::Window());
                auto content = ref new xaml_controls::Grid();
                auto marker = ref new xaml_controls::Border();
                marker->Width = 40;
                marker->Height = 40;
                marker->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(
                    255, GetRValue(markerColor), GetGValue(markerColor), GetBValue(markerColor)));
                content->Children->Append(marker);
                window1->Content = content;

                auto presenter = safe_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window1->AppWindow->Presenter);
                presenter->SetBorderAndTitleBar(hasBorder, hasBorder);
                presenter->IsAlwaysOnTop = true;
                window1->AppWindow->MoveAndResize({ 140, 140, 400, 300 });
                window1->HasTransparentBackground = setBeforeActivation;
                window1->Activate();
                Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window1.get())->QueryInterface(IID_PPV_ARGS(&windowNative)));
                VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&hwnd));
            });
            TestServices::WindowHelper->WaitForIdle();

            const auto verifyScreen = [&](bool expectTransparent, const wchar_t* step)
            {
                TestServices::WindowHelper->WaitForIdle();

                RECT clientRect{};
                VERIFY_IS_TRUE(!!::GetClientRect(hwnd, &clientRect));
                ::MapWindowPoints(hwnd, HWND_DESKTOP, reinterpret_cast<POINT*>(&clientRect), 2);
                BOOL isRenderingFrame = FALSE;
                VERIFY_SUCCEEDED(::DwmGetWindowAttribute(hwnd, DWMWA_NCRENDERING_ENABLED, &isRenderingFrame, sizeof(isRenderingFrame)));

                // Without a border nothing but the content may be visible, so include the frame and the area around
                // the window where a shadow would be. When DWM draws the frame, it covers the edge of the client area with a
                // thin outline and may round the corners. Otherwise check right up to the edge.
                RECT rect{};
                if (expectTransparent && !hasBorder)
                {
                    VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &rect));
                    ::InflateRect(&rect, 20, 20);
                }
                else
                {
                    rect = clientRect;
                    if (isRenderingFrame)
                    {
                        ::InflateRect(&rect, -4, -4);
                    }
                }

                const int markerSize = ::MulDiv(40, ::GetDpiForWindow(hwnd), USER_DEFAULT_SCREEN_DPI);
                const int width = rect.right - rect.left;
                size_t markerCount = 0;
                size_t otherCount = 0;
                size_t wrongCount = 0;
                RECT markerBounds{};
                RECT wrongBounds{};
                std::vector<std::pair<POINT, COLORREF>> wrongSamples;
                const bool matched = waitForScreen(rect, [&](const auto& colors)
                {
                    RECT marker{ LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
                    markerCount = 0;
                    markerBounds = {};
                    otherCount = 0;
                    wrongCount = 0;
                    wrongBounds = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
                    wrongSamples.clear();
                    for (int i = 0; i < static_cast<int>(colors.size()); i++)
                    {
                        if (AreColorsClose(colors[i], markerColor))
                        {
                            markerCount++;
                            marker.left = (std::min)(marker.left, static_cast<LONG>(i % width));
                            marker.right = (std::max)(marker.right, static_cast<LONG>(i % width + 1));
                            marker.top = (std::min)(marker.top, static_cast<LONG>(i / width));
                            marker.bottom = (std::max)(marker.bottom, static_cast<LONG>(i / width + 1));
                        }
                    }

                    if (markerCount > 0)
                    {
                        markerBounds = marker;
                        ::OffsetRect(&markerBounds, rect.left, rect.top);
                    }

                    // The marker has to be one solid square of the right size. Its edges can be antialiased.
                    const int minimumSize = markerSize - 2;
                    if (markerCount < static_cast<size_t>(minimumSize) * minimumSize ||
                        marker.right - marker.left > markerSize + 1 || marker.bottom - marker.top > markerSize + 1)
                    {
                        return false;
                    }

                    // It's centered in the window, so the content must not be drawn at an offset either.
                    if (std::abs((markerBounds.left + markerBounds.right) - (clientRect.left + clientRect.right)) > 4 ||
                        std::abs((markerBounds.top + markerBounds.bottom) - (clientRect.top + clientRect.bottom)) > 4)
                    {
                        return false;
                    }
                    ::InflateRect(&marker, 1, 1);

                    // Every other pixel has to match.
                    for (int i = 0; i < static_cast<int>(colors.size()); i++)
                    {
                        const POINT point{ i % width, i / width };
                        if (!::PtInRect(&marker, point))
                        {
                            otherCount++;
                            if (AreColorsClose(colors[i], behindColor) != expectTransparent)
                            {
                                // Keep a few evenly spread samples. Together with the bounds they show the shape of the area.
                                if (wrongCount % 400 == 0 && wrongSamples.size() < 12)
                                {
                                    wrongSamples.push_back({ { rect.left + point.x, rect.top + point.y }, colors[i] });
                                }
                                wrongCount++;
                                wrongBounds.left = (std::min)(wrongBounds.left, rect.left + point.x);
                                wrongBounds.right = (std::max)(wrongBounds.right, rect.left + point.x + 1);
                                wrongBounds.top = (std::min)(wrongBounds.top, rect.top + point.y);
                                wrongBounds.bottom = (std::max)(wrongBounds.bottom, rect.top + point.y + 1);
                            }
                        }
                    }
                    return wrongCount == 0;
                });
                LOG_OUTPUT(L"%s: %Iu content pixels, %Iu of %Iu other pixels are wrong", step, markerCount, wrongCount, otherCount);
                if (!matched)
                {
                    const auto logRect = [](const wchar_t* name, const RECT& r)
                    {
                        LOG_OUTPUT(L"  %s: (%d,%d)-(%d,%d), %dx%d", name, r.left, r.top, r.right, r.bottom, r.right - r.left, r.bottom - r.top);
                    };
                    RECT windowRect{};
                    RECT frameBounds{};
                    ::GetWindowRect(hwnd, &windowRect);
                    ::DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frameBounds, sizeof(frameBounds));
                    LOG_OUTPUT(L"  All in screen coordinates. DWM draws the frame: %d", isRenderingFrame);
                    logRect(L"Window", windowRect);
                    logRect(L"Client area", clientRect);
                    logRect(L"DWM frame bounds", frameBounds);
                    logRect(L"Checked area", rect);
                    logRect(L"Marker", markerBounds);
                    if (wrongCount > 0)
                    {
                        logRect(L"Wrong pixels", wrongBounds);
                        for (const auto& [point, color] : wrongSamples)
                        {
                            LOG_OUTPUT(L"  Wrong pixel at (%d,%d): #%02X%02X%02X", point.x, point.y, GetRValue(color), GetGValue(color), GetBValue(color));
                        }
                    }
                }
                if (captureFailed)
                {
                    WEX::Logging::Log::Result(WEX::Logging::TestResults::Blocked, L"The desktop stopped being capturable during the test.");
                    return false;
                }
                VERIFY_IS_TRUE(matched, step);
                return true;
            };

            if (!setBeforeActivation)
            {
                if (!verifyScreen(false, L"Opaque")) { return; }
                RunOnUIThread([&]() { window1->HasTransparentBackground = true; });
            }
            if (!verifyScreen(true, L"Transparent")) { return; }

            if (checkSystemBackdrop == CheckSystemBackdrop::Yes)
            {
                RunOnUIThread([&]() { window1->SystemBackdrop = ref new xaml_media::MicaBackdrop(); });
                if (!verifyScreen(false, L"SystemBackdrop set")) { return; }
                RunOnUIThread([&]() { window1->SystemBackdrop = nullptr; });
                if (!verifyScreen(true, L"SystemBackdrop cleared")) { return; }
            }

            RunOnUIThread([&]() { window1->HasTransparentBackground = false; });
            if (!verifyScreen(false, L"Opaque again")) { return; }
        }
    }
}

} } } } } }

#endif // MUX_PRERELEASE
