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
// with content in the title bar, whether the property is set before or after the window is shown. Reports Blocked if the
// screen can't be checked.
//
// Every step looks at the screen twice, with a different color behind the window. Where the window is transparent the pixels
// have to follow that color, and where it's opaque they must not change. That also catches a partly transparent background.
inline void VerifyShowsWindowBehind(CheckSystemBackdrop checkSystemBackdrop)
{
    using namespace test_infra;

    const COLORREF behindColors[] = { RGB(200, 60, 140), RGB(40, 200, 240) };
    const COLORREF markerColor = RGB(0, 160, 0);
    const RECT behindRect{ 40, 40, 640, 540 };

    // The solid window that has to show through.
    COLORREF behindColor = behindColors[0];
    HWND behind = nullptr;
    RunOnUIThread([&]()
    {
        behind = ::CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", nullptr, WS_POPUP | WS_VISIBLE,
            behindRect.left, behindRect.top, behindRect.right - behindRect.left, behindRect.bottom - behindRect.top,
            nullptr, nullptr, nullptr, nullptr);
        VERIFY_IS_TRUE(behind != nullptr);
        VERIFY_IS_TRUE(!!::SetWindowSubclass(behind,
            [](HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR color) -> LRESULT
            {
                if (message == WM_PAINT)
                {
                    PAINTSTRUCT paint{};
                    const HDC hdc = ::BeginPaint(hwnd, &paint);
                    ::SetDCBrushColor(hdc, *reinterpret_cast<const COLORREF*>(color));
                    ::FillRect(hdc, &paint.rcPaint, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
                    ::EndPaint(hwnd, &paint);
                    return 0;
                }
                return ::DefSubclassProc(hwnd, message, wParam, lParam);
            }, 1, reinterpret_cast<DWORD_PTR>(&behindColor)));
        ::InvalidateRect(behind, nullptr, TRUE);
    });
    auto destroyBehind = wil::scope_exit([&]() { RunOnUIThread([&]() { ::DestroyWindow(behind); }); });

    const auto countColor = [](const std::vector<COLORREF>& colors, COLORREF color)
    {
        return static_cast<size_t>(std::count_if(colors.begin(), colors.end(), [&](COLORREF c) { return AreColorsClose(c, color); }));
    };

    // Changes the color of the solid window, waits until the screen shows it, and captures part of the screen. The corner of
    // the solid window is never covered. It's in the same capture, so it proves that the new color was already composited.
    bool captureFailed = false;
    const auto captureOver = [&](COLORREF color, const RECT& rect) -> std::vector<COLORREF>
    {
        RunOnUIThread([&]()
        {
            behindColor = color;
            ::InvalidateRect(behind, nullptr, TRUE);
            ::UpdateWindow(behind);
        });
        const int behindWidth = behindRect.right - behindRect.left;
        for (int attempt = 0; attempt < 20; attempt++)
        {
            ::DwmFlush();
            const auto screen = TryCaptureScreen(behindRect);
            captureFailed = screen.empty();
            if (!captureFailed && AreColorsClose(screen[static_cast<size_t>(10) * behindWidth + 10], color))
            {
                std::vector<COLORREF> colors;
                for (LONG y = rect.top; y < rect.bottom; y++)
                {
                    const auto row = screen.begin() + static_cast<size_t>(y - behindRect.top) * behindWidth;
                    colors.insert(colors.end(), row + (rect.left - behindRect.left), row + (rect.right - behindRect.left));
                }
                return colors;
            }
            ::Sleep(50);
        }
        return {};
    };

    // Composition is asynchronous and a backdrop can fade in, so poll until the screen has the expected content.
    const auto waitForScreen = [&](const std::function<bool()>& isExpected)
    {
        for (int attempt = 0; attempt < 50; attempt++)
        {
            if (isExpected())
            {
                return true;
            }
            ::Sleep(100);
        }
        return false;
    };

    TestServices::WindowHelper->WaitForIdle();
    if (!waitForScreen([&]()
        {
            return std::all_of(std::begin(behindColors), std::end(behindColors), [&](COLORREF color)
            {
                const auto colors = captureOver(color, behindRect);
                return !colors.empty() && countColor(colors, color) == colors.size();
            });
        }))
    {
        WEX::Logging::Log::Result(WEX::Logging::TestResults::Blocked,
            captureFailed ? L"The desktop can't be captured, so transparency can't be checked." :
            L"Something covers the solid window, so transparency can't be checked.");
        return;
    }

    const std::pair<bool, bool> frames[] = { { true, false }, { true, true }, { false, false } };
    for (const auto& frame : frames)
    {
        const bool hasBorder = frame.first;
        const bool extendsIntoTitleBar = frame.second;
        for (const bool setBeforeActivation : { true, false })
        {
            LOG_OUTPUT(L"Border: %d, content in title bar: %d, set before activation: %d", hasBorder, extendsIntoTitleBar, setBeforeActivation);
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
                window1->ExtendsContentIntoTitleBar = extendsIntoTitleBar;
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

                // With content in the title bar, the client area reaches the top of the window. Check that far up, except for
                // DWM's outline, its rounded corners and the caption buttons.
                const int dpi = ::GetDpiForWindow(hwnd);
                RECT skippedCorners[2]{};
                if (extendsIntoTitleBar)
                {
                    rect.top = clientRect.top + ::MulDiv(2, dpi, USER_DEFAULT_SCREEN_DPI);
                    const int cornerSize = ::MulDiv(8, dpi, USER_DEFAULT_SCREEN_DPI);
                    int buttonsWidth = 0;
                    int buttonsHeight = 0;
                    RunOnUIThread([&]()
                    {
                        buttonsWidth = window1->AppWindow->TitleBar->RightInset;
                        buttonsHeight = window1->AppWindow->TitleBar->Height;
                    });
                    skippedCorners[0] = { clientRect.left, clientRect.top, clientRect.left + cornerSize, clientRect.top + cornerSize };
                    skippedCorners[1] = { clientRect.right - buttonsWidth, clientRect.top, clientRect.right, clientRect.top + buttonsHeight };
                }

                const int markerSize = ::MulDiv(40, dpi, USER_DEFAULT_SCREEN_DPI);
                const int width = rect.right - rect.left;
                size_t markerCount = 0;
                size_t otherCount = 0;
                size_t wrongCount = 0;
                RECT markerBounds{};
                RECT wrongBounds{};
                size_t markerHoleCount = 0;
                std::vector<std::pair<POINT, std::pair<COLORREF, COLORREF>>> wrongSamples;
                const bool matched = waitForScreen([&]()
                {
                    const auto first = captureOver(behindColors[0], rect);
                    const auto second = captureOver(behindColors[1], rect);
                    if (first.empty() || second.empty())
                    {
                        return false;
                    }
                    const auto isMarker = [&](size_t i) { return AreColorsClose(first[i], markerColor) && AreColorsClose(second[i], markerColor); };

                    RECT marker{ LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
                    markerCount = 0;
                    markerBounds = {};
                    otherCount = 0;
                    wrongCount = 0;
                    wrongBounds = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
                    markerHoleCount = 0;
                    wrongSamples.clear();
                    for (int i = 0; i < static_cast<int>(first.size()); i++)
                    {
                        if (isMarker(i))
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

                    // The marker has to be a square of the right size. Its edges can be antialiased.
                    const int minimumSize = markerSize - 2;
                    if (markerCount == 0 ||
                        marker.right - marker.left < minimumSize || marker.bottom - marker.top < minimumSize ||
                        marker.right - marker.left > markerSize + 1 || marker.bottom - marker.top > markerSize + 1)
                    {
                        return false;
                    }

                    // Inside those edges, every pixel has to have its color.
                    for (LONG y = marker.top + 1; y < marker.bottom - 1; y++)
                    {
                        for (LONG x = marker.left + 1; x < marker.right - 1; x++)
                        {
                            markerHoleCount += isMarker(static_cast<size_t>(y) * width + x) ? 0 : 1;
                        }
                    }

                    // It's centered in the window, so the content must not be drawn at an offset either.
                    if (std::abs((markerBounds.left + markerBounds.right) - (clientRect.left + clientRect.right)) > 4 ||
                        std::abs((markerBounds.top + markerBounds.bottom) - (clientRect.top + clientRect.bottom)) > 4)
                    {
                        return false;
                    }
                    ::InflateRect(&marker, 1, 1);

                    // Every other pixel has to follow the color behind the window, or not depend on it at all.
                    for (int i = 0; i < static_cast<int>(first.size()); i++)
                    {
                        const POINT point{ i % width, i / width };
                        const POINT screenPoint{ rect.left + point.x, rect.top + point.y };
                        if (!::PtInRect(&marker, point) && !::PtInRect(&skippedCorners[0], screenPoint) &&
                            !::PtInRect(&skippedCorners[1], screenPoint))
                        {
                            otherCount++;
                            const bool isExpected = expectTransparent ?
                                AreColorsClose(first[i], behindColors[0]) && AreColorsClose(second[i], behindColors[1]) :
                                AreColorsClose(first[i], second[i]);
                            if (!isExpected)
                            {
                                // Keep a few evenly spread samples. Together with the bounds they show the shape of the area.
                                if (wrongCount % 400 == 0 && wrongSamples.size() < 12)
                                {
                                    wrongSamples.push_back({ screenPoint, { first[i], second[i] } });
                                }
                                wrongCount++;
                                wrongBounds.left = (std::min)(wrongBounds.left, screenPoint.x);
                                wrongBounds.right = (std::max)(wrongBounds.right, screenPoint.x + 1);
                                wrongBounds.top = (std::min)(wrongBounds.top, screenPoint.y);
                                wrongBounds.bottom = (std::max)(wrongBounds.bottom, screenPoint.y + 1);
                            }
                        }
                    }
                    return wrongCount == 0 && markerHoleCount == 0;
                });
                LOG_OUTPUT(L"%s: %Iu content pixels with %Iu wrong pixels inside, %Iu of %Iu other pixels are wrong",
                    step, markerCount, markerHoleCount, wrongCount, otherCount);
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
                        for (const auto& [point, colors] : wrongSamples)
                        {
                            const auto& [first, second] = colors;
                            LOG_OUTPUT(L"  Wrong pixel at (%d,%d): #%02X%02X%02X, then #%02X%02X%02X", point.x, point.y,
                                GetRValue(first), GetGValue(first), GetBValue(first), GetRValue(second), GetGValue(second), GetBValue(second));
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
