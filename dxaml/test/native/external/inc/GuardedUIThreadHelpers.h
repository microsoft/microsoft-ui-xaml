// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <exception>
#include <functional>
#include <XamlTailored.h>

// Helpers for tests that run product calls on the UI thread. Include this file, then add
//     using Microsoft::UI::Xaml::Tests::Common::Guarded::RunOnUIThread;
// inside the test file's anonymous namespace so that unqualified RunOnUIThread calls use the guarded version.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common { namespace Guarded {

// A Platform::Exception that escapes a lambda running on the UI thread terminates the test host, and any other exception
// (including the VerifyFailureException of a failed VERIFY) is swallowed by the UI thread dispatch (WEX::SafeInvoke), which
// would let the test continue on state that failed its check. This runs the body on the UI thread, turns a Platform::Exception
// into a test failure and re-raises every other exception, including a failed VERIFY, on the calling test thread once the
// lambda has returned, so the test method ends at the first failed check. A failed VERIFY also ends the lambda itself.
template <typename TBody>
inline void RunOnUIThread(TBody body)
{
    HRESULT hr = S_OK;
    std::exception_ptr failure;
    Common::RunOnUIThread([&]()
    {
        try
        {
            body();
        }
        catch (Platform::Exception^ e)
        {
            hr = e->HResult;
        }
        catch (...)
        {
            failure = std::current_exception();
        }
    });
    if (failure)
    {
        std::rethrow_exception(failure);
    }
    VERIFY_SUCCEEDED(hr);
}

// Evaluates condition on the UI thread once per UI tick until it holds or maxTicks ticks have passed. Returns whether
// it held. An exception thrown by the condition is logged and counts as "not met"; a failed VERIFY inside it fails the test.
inline bool WaitForConditionOnUIThread(const std::function<bool()>& condition, int maxTicks = 60)
{
    for (int tick = 0; tick < maxTicks; ++tick)
    {
        bool met = false;
        std::exception_ptr failure;
        Common::RunOnUIThread([&]()
        {
            try
            {
                met = condition();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Condition threw 0x%08X", e->HResult);
            }
            catch (...)
            {
                failure = std::current_exception();
            }
        });
        if (failure)
        {
            std::rethrow_exception(failure);
        }
        if (met)
        {
            return true;
        }
        test_infra::TestServices::WindowHelper->SynchronouslyTickUIThread(1);
    }
    return false;
}

} } } } } }
