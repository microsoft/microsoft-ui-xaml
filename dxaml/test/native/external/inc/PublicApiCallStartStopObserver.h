// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Helper for tests that check the PublicApiCall events that generated Xaml API wrappers write: a start event
// (IsStart true, HR 0) when the call is entered and a stop event (IsStart false, HR = the call's HRESULT) when it
// returns. Unlike ObservePublicApiCall in PublicApiCallEventTestHelpers.h, which matches an event of the method by name
// and HRESULT only (so for a successful call either event satisfies it), this observer also matches the IsStart field,
// so the start event and the stop event are each required.
//
// The ETW waiter keeps one waiter per provider and task name, so the two events are observed one after the other: the
// action runs once while waiting for the start event and once more while waiting for the stop event. Pass a different
// repeatAction when running the action a second time would change what the test checks afterwards.
//
// Include <MUX-ETWEvents.h> before this header. The caller keeps a TraceConsumerSession with the Xaml provider enabled
// around the calls.

#include <functional>
#include "ETWWaiterProxy.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common { namespace HostingCoverage {

    struct PublicApiCallObservation
    {
        bool startObserved = false;
        bool stopObserved = false;
    };

    namespace PublicApiCallStartStopDetails
    {
        inline bool WaitForEvent(const wchar_t* label, const wchar_t* methodName, bool isStart, HRESULT hr, const std::function<void()>& action)
        {
            wchar_t criteria[200] = {};
            swprintf_s(criteria, L"@MethodName='%s' and @HR=%u and @IsStart=%d", methodName, static_cast<uint32_t>(hr), isStart ? 1 : 0);

            bool observed = false;
            {
                ETWWaiterProxy waiter;
                waiter.Start(WINDOWS_UI_XAML_ETW_PROVIDER, ref new Platform::String(L"PublicApiCall"), ref new Platform::String(criteria));
                action();
                try
                {
                    waiter.WaitFor(10000);
                    observed = true;
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"%s: waiting for the %s event failed with 0x%08X", label, isStart ? L"start" : L"stop", e->HResult);
                }
            }
            return observed;
        }
    }

    // Runs the action while waiting for the start event (HR 0) of the method, then runs repeatAction (or the action
    // again) while waiting for its stop event (HR = stopHr).
    inline PublicApiCallObservation ObservePublicApiCallStartAndStop(const wchar_t* label, const wchar_t* methodName, HRESULT stopHr, const std::function<void()>& action, const std::function<void()>& repeatAction = nullptr)
    {
        PublicApiCallObservation observation;
        observation.startObserved = PublicApiCallStartStopDetails::WaitForEvent(label, methodName, true, S_OK, action);
        observation.stopObserved = PublicApiCallStartStopDetails::WaitForEvent(label, methodName, false, stopHr, repeatAction ? repeatAction : action);
        LOG_OUTPUT(L"%s: start event (HR 0) %s, stop event (HR 0x%08X) %s", label,
            observation.startObserved ? L"observed" : L"NOT observed", static_cast<unsigned int>(stopHr), observation.stopObserved ? L"observed" : L"NOT observed");
        return observation;
    }

} } } } } }
