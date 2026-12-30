// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <chrono>
#include <functional>
#include <string>
#include <evntprov.h>
#include <ETWWaiterProxy.h>
#include <MUX-ETWEvents.h>

// Shared helpers of the graphics tests that check Xaml API results, object identity and the tracing of public API calls.
// Generated Xaml public API wrappers write a XamlTelemetry PublicApiCall start event (IsStart true, HR 0) and a stop
// event (IsStart false, HR = the call's result) only while a session has the Microsoft-Windows-XAML provider enabled.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace XamlApiTesting {

        // Returns S_OK, or the HRESULT of the Platform::Exception that 'action' throws.
        template <typename TAction>
        HRESULT CallAndGetHResult(TAction action)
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

        inline Microsoft::WRL::ComPtr<IUnknown> GetIdentity(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity)));
            return identity;
        }

        // Compares COM identity (IUnknown); two hats of one object can differ as pointers.
        inline bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == second;
            }
            return GetIdentity(first).Get() == GetIdentity(second).Get();
        }

        inline std::wstring ToString(const GUID& guid)
        {
            wchar_t buffer[64] = {};
            ::StringFromGUID2(guid, buffer, ARRAYSIZE(buffer));
            return buffer;
        }

        // A registration of the Microsoft-Windows-XAML provider GUID made by the test. ETW notifies every registration
        // of a GUID asynchronously when a session enables it, so a registration made BEFORE the session starts sees the
        // enable notification about when Microsoft.UI.Xaml.dll's own registration does.
        class XamlProviderRegistration
        {
        public:
            XamlProviderRegistration()
            {
                if (::EventRegister(&WINDOWS_UI_XAML_ETW_PROVIDER, nullptr, nullptr, &m_handle) != ERROR_SUCCESS)
                {
                    m_handle = 0;
                }
            }

            ~XamlProviderRegistration()
            {
                if (m_handle != 0)
                {
                    ::EventUnregister(m_handle);
                }
            }

            XamlProviderRegistration(const XamlProviderRegistration&) = delete;
            XamlProviderRegistration& operator=(const XamlProviderRegistration&) = delete;

            // Waits (bounded) until a session has enabled the provider; false if it did not happen within the bound.
            bool WaitForEnabled(std::chrono::milliseconds timeout) const
            {
                if (m_handle == 0)
                {
                    return false;
                }
                const auto deadline = std::chrono::steady_clock::now() + timeout;
                while (!::EventProviderEnabled(m_handle, 0 /*any level*/, 0 /*any keyword*/))
                {
                    if (std::chrono::steady_clock::now() >= deadline)
                    {
                        return false;
                    }
                    ::Sleep(50);
                }
                return true;
            }

        private:
            REGHANDLE m_handle = 0;
        };

        // Runs 'call' on the calling thread while an ETW waiter session (which enables the provider) waits for the stop
        // event of 'methodName' with result 'expectedHr'; returns whether that event arrived within the bound. Only one
        // waiter per event name can be active at a time, so calls are observed one after another.
        inline bool CallAndWaitForPublicApiCallStop(const wchar_t* methodName, HRESULT expectedHr, const std::function<void()>& call)
        {
            wchar_t criteria[256] = {};
            swprintf_s(criteria, L"@MethodName='%s' and @IsStart=0 and @HR=%u", methodName, static_cast<uint32_t>(expectedHr));
            bool observed = false;
            {
                XamlProviderRegistration registration;
                Microsoft::UI::Xaml::Tests::Common::ETWWaiterProxy waiter;
                waiter.Start(WINDOWS_UI_XAML_ETW_PROVIDER, ref new Platform::String(L"PublicApiCall"), ref new Platform::String(criteria));
                // A call made before Microsoft.UI.Xaml.dll got the enable notification would not be traced. Wait for it on
                // the test's own registration; the short margin covers the gap between two registrations' callbacks.
                if (registration.WaitForEnabled(std::chrono::milliseconds(10000)))
                {
                    ::Sleep(250);
                }
                else
                {
                    LOG_OUTPUT(L"The Microsoft-Windows-XAML provider was not reported enabled within the bound");
                }
                call();
                try
                {
                    waiter.WaitFor(10000);
                    observed = true;
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Waiting for the PublicApiCall event failed with 0x%08X", e->HResult);
                }
            }
            LOG_OUTPUT(L"PublicApiCall stop event matching [%s]: %s", criteria, observed ? L"observed" : L"NOT observed");
            return observed;
        }

    } } }
} } } }
