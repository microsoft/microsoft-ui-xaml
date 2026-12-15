// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Helpers for tests that check the PublicApiCall events (ApiFunctionCallStart/Stop) that generated Xaml API wrappers
// write. Include <MUX-ETWEvents.h> before this header. The caller keeps a TraceConsumerSession with the Xaml provider
// enabled around the calls.

#include <functional>
#include "ETWWaiterProxy.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common { namespace HostingCoverage {

    // Selects a PublicApiCall event by method name and HR. The start event always carries HR 0 and the stop event the
    // call's HRESULT, so for a failing call HR 0 selects the start event and the failure selects the stop event.
    inline Platform::String^ PublicApiCallCriteria(const wchar_t* methodName, HRESULT hr)
    {
        wchar_t criteria[160] = {};
        swprintf_s(criteria, L"@MethodName='%s' and @HR=%u", methodName, static_cast<uint32_t>(hr));
        return ref new Platform::String(criteria);
    }

    // Runs the action while waiting for the first PublicApiCall event that matches the criteria, and returns whether it
    // arrived within the bound. Other Xaml activity in the process writes PublicApiCall events too, so events are matched
    // by method name and HR instead of being counted.
    inline bool ObservePublicApiCall(const wchar_t* label, Platform::String^ criteria, const std::function<void()>& action)
    {
        bool observed = false;
        {
            ETWWaiterProxy waiter;
            waiter.Start(WINDOWS_UI_XAML_ETW_PROVIDER, ref new Platform::String(L"PublicApiCall"), criteria);
            action();
            try
            {
                waiter.WaitFor(10000);
                observed = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s: waiting for the event failed with 0x%08X", label, e->HResult);
            }
        }
        LOG_OUTPUT(L"%s: PublicApiCall matching [%s] %s", label, criteria->Data(), observed ? L"observed" : L"NOT observed");
        return observed;
    }

} } } } } }
