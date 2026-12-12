// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Helpers shared by the island hosting, core services and lifetime integration tests of External.Foundation and
// External.Framework. Framework does not have controls\inc (ControlHelper.h) on its include path.

#include <XamlTailored.h>
#include <TestEvent.h>
#include <Microsoft.UI.Interop.h>
#include <wil/resource.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace IslandCoreTestHelpers
{
    // COM identity of two non-null references (hats of different interfaces of one object can differ). Never throws.
    inline bool SameObject(IUnknown* first, IUnknown* second)
    {
        Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
        Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
        return first && second
            && SUCCEEDED(first->QueryInterface(IID_PPV_ARGS(&firstIdentity)))
            && SUCCEEDED(second->QueryInterface(IID_PPV_ARGS(&secondIdentity)))
            && firstIdentity.Get() == secondIdentity.Get();
    }

    inline bool SameObject(Platform::Object^ first, Platform::Object^ second)
    {
        return SameObject(reinterpret_cast<IUnknown*>(first), reinterpret_cast<IUnknown*>(second));
    }

    // Runs a call that may throw and returns its HRESULT (S_OK if it returned normally).
    template <typename TAction>
    HRESULT CaptureHResult(const TAction& action)
    {
        try
        {
            action();
            return S_OK;
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
    }

    // Releases test-held XAML objects on the UI thread when the scope ends, also after a failed verification. Never throws.
    template <typename TRelease>
    auto ReleaseOnUIThreadNoThrow(TRelease release)
    {
        return wil::scope_exit([release]()
        {
            try
            {
                Microsoft::UI::Xaml::Tests::Common::RunOnUIThread(release);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing test objects on the UI thread failed.");
            }
        });
    }

    // Sets main-window content created on the UI thread and waits for idle.
    inline void LoadMainWindowContent(const std::function<xaml::UIElement^()>& create)
    {
        Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]() { test_infra::TestServices::WindowHelper->WindowContent = create(); });
        test_infra::TestServices::WindowHelper->WaitForIdle();
    }

    // The window of a WindowId, or null.
    inline HWND HwndOf(mu::WindowId id)
    {
        HWND hwnd = nullptr;
        return SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(ABI::Microsoft::UI::WindowId{ id.Value }, &hwnd)) ? hwnd : nullptr;
    }

    // Throws on failure.
    inline mu::WindowId WindowIdOf(HWND hwnd)
    {
        ABI::Microsoft::UI::WindowId id = {};
        const HRESULT hr = ABI::Microsoft::UI::GetWindowIdFromWindow(hwnd, &id);
        if (FAILED(hr))
        {
            throw Platform::Exception::CreateException(hr);
        }
        return mu::WindowId{ id.Value };
    }

    // UI thread only. A shown, not activated top-level tool window; destroy it on the same thread.
    inline HWND CreateHostWindow(int x, int y, int width, int height)
    {
        static const wchar_t* className = L"IslandCoreTestHelpers_Host";
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ::DefWindowProcW;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.lpszClassName = className;
        ::RegisterClassExW(&wc); // Fails harmlessly with ERROR_CLASS_ALREADY_EXISTS on later calls.
        HWND hwnd = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, className, className, WS_POPUP, x, y, width, height,
            nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
        if (hwnd)
        {
            ::ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        }
        return hwnd;
    }

    // A DesktopWindowXamlSource island in a top-level window of the UI thread.
    struct IslandHost
    {
        HWND hwnd = nullptr;
        xaml_hosting::DesktopWindowXamlSource^ source;
        bool initialized = false;
    };

    // UI thread only. Fills the caller-owned host, so that the caller's cleanup also sees a partly opened host.
    inline void OpenIslandHost(IslandHost& host, int x, int y, int width, int height, xaml::UIElement^ content)
    {
        host.hwnd = CreateHostWindow(x, y, width, height);
        if (!host.hwnd)
        {
            return;
        }
        host.source = ref new xaml_hosting::DesktopWindowXamlSource();
        host.source->Initialize(WindowIdOf(host.hwnd));
        host.source->SiteBridge->MoveAndResize({ 0, 0, width, height });
        host.source->Content = content;
        host.initialized = true;
    }

    // Closes the popups, then the island and its window, on the UI thread. Never throws.
    inline void CloseIslandHostNoThrow(IslandHost& host, const std::vector<xaml_primitives::Popup^>& popups = {})
    {
        try
        {
            Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
            {
                for (auto popup : popups)
                {
                    if (popup)
                    {
                        try { popup->IsOpen = false; } catch (...) { LOG_OUTPUT(L"Cleanup: closing a popup failed."); }
                    }
                }
                if (host.source)
                {
                    try
                    {
                        host.source->Content = nullptr;
                        delete host.source; // IClosable.Close
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Cleanup: closing a DesktopWindowXamlSource failed.");
                    }
                    host.source = nullptr;
                }
                if (host.hwnd)
                {
                    ::DestroyWindow(host.hwnd);
                    host.hwnd = nullptr;
                }
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Cleanup: closing the test island failed.");
        }
    }

    struct IslandScreenPoint
    {
        wf::Point offset;
        wf::Point target;
    };

    // UI thread only. The screen origin of the island that hosts the element and an element point in screen pixels, as
    // XAML computes them for popup placement.
    inline IslandScreenPoint ReadIslandScreenPoint(xaml::UIElement^ element, wf::Point point)
    {
        IslandScreenPoint result = {};
        wf::Rect available = {};
        wf::Rect inputPane = {};
        test_infra::TestServices::WindowHelper->GetAvailableMonitorBounds(element, point, &available, &result.offset, &result.target, &inputPane);
        return result;
    }

    struct IidReport
    {
        HRESULT hr = E_PENDING;
        std::vector<GUID> iids;
        int failedQIs = 0;

        bool Contains(REFIID iid) const { return std::find(iids.begin(), iids.end(), iid) != iids.end(); }
    };

    // IInspectable::GetIids, then QueryInterface for every reported IID.
    inline IidReport ReadIids(IInspectable* inspectable)
    {
        IidReport report;
        ULONG count = 0;
        IID* reported = nullptr;
        report.hr = inspectable->GetIids(&count, &reported);
        if (SUCCEEDED(report.hr))
        {
            for (ULONG i = 0; i < count; ++i)
            {
                report.iids.push_back(reported[i]);
                Microsoft::WRL::ComPtr<IUnknown> unknown;
                if (FAILED(inspectable->QueryInterface(reported[i], reinterpret_cast<void**>(unknown.GetAddressOf()))))
                {
                    ++report.failedQIs;
                }
            }
            ::CoTaskMemFree(reported);
        }
        return report;
    }

    inline HRESULT ReadRuntimeClassName(IInspectable* inspectable, std::wstring* name)
    {
        HSTRING className = nullptr;
        const HRESULT hr = inspectable->GetRuntimeClassName(&className);
        if (SUCCEEDED(hr))
        {
            *name = ::WindowsGetStringRawBuffer(className, nullptr);
            ::WindowsDeleteString(className);
        }
        return hr;
    }

    // A RenderTargetBitmap capture; BGRA8 pixels read as little-endian 0xAARRGGBB.
    struct PixelCapture
    {
        bool succeeded = false;
        int width = 0;
        int height = 0;
        std::vector<uint32_t> pixels;

        size_t CountOf(uint32_t color) const
        {
            return static_cast<size_t>(std::count(pixels.begin(), pixels.end(), color));
        }

        // 0 outside the capture.
        uint32_t At(int x, int y) const
        {
            if (x < 0 || y < 0 || x >= width || y >= height)
            {
                return 0;
            }
            return pixels[static_cast<size_t>(y) * width + x];
        }
    };

    // Captures the element with RenderTargetBitmap. The bitmap stays in by-value shared state until RenderAsync and
    // GetPixelsAsync complete (30 s each); a failed, timed-out or partial capture has succeeded == false.
    inline PixelCapture CapturePixels(xaml::UIElement^ element)
    {
        struct State
        {
            Microsoft::UI::Xaml::Tests::Common::Event rendered;
            Microsoft::UI::Xaml::Tests::Common::Event gotPixels;
            HRESULT renderResult = E_PENDING;
            HRESULT pixelsResult = E_PENDING;
            xaml_media::Imaging::RenderTargetBitmap^ rtb;
            ::Windows::Storage::Streams::IBuffer^ buffer;
        };
        auto state = std::make_shared<State>();
        auto toResult = [](wf::AsyncStatus status, wf::IAsyncInfo^ info)
        {
            try
            {
                return status == wf::AsyncStatus::Completed ? S_OK
                    : status == wf::AsyncStatus::Error ? static_cast<HRESULT>(info->ErrorCode.Value)
                    : HRESULT_FROM_WIN32(ERROR_CANCELLED);
            }
            catch (...)
            {
                return E_FAIL;
            }
        };
        auto releaseBitmap = [state]()
        {
            try
            {
                Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]() { state->buffer = nullptr; state->rtb = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the RenderTargetBitmap failed.");
            }
        };

        PixelCapture capture;
        Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            try
            {
                state->rtb = ref new xaml_media::Imaging::RenderTargetBitmap();
                state->rtb->RenderAsync(element)->Completed = ref new wf::AsyncActionCompletedHandler(
                    [state, toResult](wf::IAsyncAction^ action, wf::AsyncStatus status)
                {
                    state->renderResult = toResult(status, action);
                    state->rendered.Set();
                });
            }
            catch (Platform::Exception^ e)
            {
                state->renderResult = e->HResult;
                state->rendered.Set();
            }
        });
        if (!state->rendered.WaitForNoThrow(std::chrono::seconds(30)))
        {
            LOG_OUTPUT(L"RenderAsync did not complete.");
            return capture;
        }
        if (FAILED(state->renderResult))
        {
            LOG_OUTPUT(L"RenderAsync failed: 0x%08x", static_cast<unsigned>(state->renderResult));
            releaseBitmap();
            return capture;
        }

        Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            try
            {
                state->rtb->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [state, toResult](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus status)
                {
                    HRESULT hr = toResult(status, operation);
                    if (SUCCEEDED(hr))
                    {
                        try { state->buffer = operation->GetResults(); }
                        catch (Platform::Exception^ e) { hr = e->HResult; }
                    }
                    state->pixelsResult = hr;
                    state->gotPixels.Set();
                });
            }
            catch (Platform::Exception^ e)
            {
                state->pixelsResult = e->HResult;
                state->gotPixels.Set();
            }
        });
        if (!state->gotPixels.WaitForNoThrow(std::chrono::seconds(30)))
        {
            LOG_OUTPUT(L"GetPixelsAsync did not complete.");
            return capture;
        }
        if (FAILED(state->pixelsResult))
        {
            LOG_OUTPUT(L"GetPixelsAsync failed: 0x%08x", static_cast<unsigned>(state->pixelsResult));
            releaseBitmap();
            return capture;
        }

        Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            const int width = state->rtb->PixelWidth;
            const int height = state->rtb->PixelHeight;
            auto buffer = state->buffer;
            if (width > 0 && height > 0 && buffer != nullptr && buffer->Length == static_cast<unsigned int>(width) * height * 4)
            {
                auto bytes = ref new Platform::Array<byte>(buffer->Length);
                ::Windows::Storage::Streams::DataReader::FromBuffer(buffer)->ReadBytes(bytes);
                capture.pixels.resize(buffer->Length / 4);
                memcpy(capture.pixels.data(), bytes->Data, buffer->Length);
                capture.width = width;
                capture.height = height;
                capture.succeeded = true;
            }
        });
        releaseBitmap();
        return capture;
    }
}
