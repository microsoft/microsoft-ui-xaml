// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Small helpers shared by the Window, Application and hosting integration tests (desktop Window lifetime, HRESULT
// capture, COM identity and restricted error info).

#include <microsoft.ui.xaml.window.h> // IWindowNative
#include <roerrorapi.h>
#include <wrl.h>
#include <functional>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common { namespace HostingCoverage {

    // The COM identity of an object, for comparing objects reached through different interfaces. The pointer is not
    // owned: compare it only while the object is known to be alive.
    inline IUnknown* IdentityOf(IUnknown* value)
    {
        if (value == nullptr)
        {
            return nullptr;
        }

        Microsoft::WRL::ComPtr<IUnknown> identity;
        if (FAILED(value->QueryInterface(IID_PPV_ARGS(&identity))))
        {
            return nullptr;
        }
        return identity.Get();
    }

    inline IUnknown* IdentityOf(Platform::Object^ value)
    {
        return IdentityOf(reinterpret_cast<IUnknown*>(value));
    }

    template <typename T>
    ULONG GetReferenceCount(T* object)
    {
        object->AddRef();
        return object->Release();
    }

    // Discards the calling thread's restricted error info, so that a following check sees only new errors.
    inline void ClearRestrictedErrorInfo()
    {
        Microsoft::WRL::ComPtr<IRestrictedErrorInfo> errorInfo;
        std::ignore = ::GetRestrictedErrorInfo(&errorInfo);
    }

    // Takes the calling thread's restricted error info and returns its HRESULT, or S_OK when there is none.
    inline HRESULT TakeOriginatedError()
    {
        Microsoft::WRL::ComPtr<IRestrictedErrorInfo> errorInfo;
        if (FAILED(::GetRestrictedErrorInfo(&errorInfo)) || errorInfo == nullptr)
        {
            return S_OK;
        }

        wil::unique_bstr description;
        wil::unique_bstr restrictedDescription;
        wil::unique_bstr capabilitySid;
        HRESULT error = S_OK;
        if (FAILED(errorInfo->GetErrorDetails(description.put(), &error, restrictedDescription.put(), capabilitySid.put())))
        {
            return E_UNEXPECTED;
        }
        return error;
    }

    // Runs a Xaml call that may throw and returns its HRESULT, so that an exception can't escape a UI-thread callback.
    inline HRESULT CallAndGetHResult(const std::function<void()>& call)
    {
        try
        {
            call();
            return S_OK;
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
    }

    // Runs one cleanup step on the UI thread. A failure is logged and does not escape, so that the following cleanup
    // steps still run.
    inline void RunCleanupStepOnUIThread(const std::function<void()>& step) noexcept
    {
        try
        {
            RunOnUIThread([&]()
            {
                const HRESULT hr = CallAndGetHResult(step);
                if (FAILED(hr))
                {
                    LOG_OUTPUT(L"A cleanup step failed on the UI thread: 0x%08X", hr);
                }
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Running a cleanup step on the UI thread failed.");
        }
    }

    inline HWND GetWindowHandle(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&windowNative)));

        HWND windowHandle = nullptr;
        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&windowHandle));
        VERIFY_IS_TRUE(windowHandle != nullptr);
        return windowHandle;
    }

    // A desktop Window owned by the test. Create it on the UI thread; it is closed and released on the UI thread on
    // every exit path. Closing an already-closed Window is allowed.
    class ScopedDesktopWindow
    {
    public:
        ScopedDesktopWindow() = default;

        ~ScopedDesktopWindow()
        {
            CloseNoThrow();
        }

        ScopedDesktopWindow(const ScopedDesktopWindow&) = delete;
        ScopedDesktopWindow& operator=(const ScopedDesktopWindow&) = delete;
        ScopedDesktopWindow(ScopedDesktopWindow&&) = delete;
        ScopedDesktopWindow& operator=(ScopedDesktopWindow&&) = delete;

        // Call on the UI thread.
        void Create()
        {
            VERIFY_IS_NULL(m_window);
            m_window = ref new xaml::Window();
        }

        xaml::Window^ get() const { return m_window; }
        xaml::Window^ operator->() const { return m_window; }

        void CloseNoThrow() noexcept
        {
            if (m_window == nullptr)
            {
                return;
            }

            try
            {
                RunOnUIThread([this]()
                {
                    const HRESULT hr = CallAndGetHResult([this]() { m_window->Close(); });
                    if (FAILED(hr))
                    {
                        LOG_OUTPUT(L"Window.Close failed during cleanup: 0x%08X", hr);
                    }
                    m_window = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Closing the test Window on the UI thread failed.");
            }
        }

    private:
        xaml::Window^ m_window = nullptr;
    };

    // Releases COM pointers that refer to Xaml objects on the UI thread.
    template <typename... TComPtrs>
    void ReleaseOnUIThreadNoThrow(TComPtrs&... pointers) noexcept
    {
        try
        {
            RunOnUIThread([&]()
            {
                (pointers.Reset(), ...);
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Releasing Xaml interfaces on the UI thread failed.");
        }
    }

    // Activating a desktop Window takes the foreground from the test host. Gives it back so that later tests that
    // depend on keyboard focus are not affected.
    inline void RestoreHostForegroundNoThrow() noexcept
    {
        try
        {
            if (!test_infra::TestServices::WindowHelper->IsFocusedWindow)
            {
                test_infra::TestServices::WindowHelper->RestoreForegroundWindow();
                test_infra::TestServices::WindowHelper->WaitForIdle();
            }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Restoring the test host as the foreground window failed.");
        }
    }

    // Polls a UI-thread condition between idle waits. Returns whether it became true within the bound.
    inline bool WaitForUICondition(const std::function<bool()>& condition, const wchar_t* description)
    {
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            bool satisfied = false;
            RunOnUIThread([&]() { satisfied = condition(); });
            if (satisfied)
            {
                return true;
            }

            test_infra::TestServices::WindowHelper->WaitForIdle();
            ::Sleep(50);
        }

        LOG_OUTPUT(L"Timed out waiting for: %s", description);
        return false;
    }

} } } } } }
