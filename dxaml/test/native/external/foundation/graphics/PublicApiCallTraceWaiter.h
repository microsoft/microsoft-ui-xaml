// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <functional>
#include <ETWWaiterProxy.h>
#include <MUX-ETWEvents.h>

// Helpers for tests of the tracing of Xaml public API calls. Generated Xaml public API wrappers write a XamlTelemetry
// PublicApiCall start event (IsStart true, HR 0) and a stop event (IsStart false, HR = the call's result) only while a
// session has the Microsoft-Windows-XAML provider enabled.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace PublicApiTracing {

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

        // Runs 'call' on the calling thread while an ETW waiter session (which enables the provider) waits for the stop
        // event of 'methodName' with result 'expectedHr'; returns whether that event arrived within the bound. Only one
        // waiter per event name can be active at a time, so calls are observed one after another.
        inline bool CallAndWaitForPublicApiCallStop(const wchar_t* methodName, HRESULT expectedHr, const std::function<void()>& call)
        {
            wchar_t criteria[256] = {};
            swprintf_s(criteria, L"@MethodName='%s' and @IsStart=0 and @HR=%u", methodName, static_cast<uint32_t>(expectedHr));
            bool observed = false;
            {
                Microsoft::UI::Xaml::Tests::Common::ETWWaiterProxy waiter;
                waiter.Start(WINDOWS_UI_XAML_ETW_PROVIDER, ref new Platform::String(L"PublicApiCall"), ref new Platform::String(criteria));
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
