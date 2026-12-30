// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <evntprov.h>
#include <intrin.h>
#include <cstdint>
#include <type_traits>

template <typename Telemetry>
class WinUIAbiTrace final
{
public:
    template <typename Callback>
    static auto Invoke(_In_opt_ const void* object, _In_z_ PCSTR method,
        _In_opt_ const void* caller, Callback&& callback) -> decltype(callback())
    {
        using Result = decltype(callback());
        WinUIAbiTrace trace(object, method, caller, std::is_same<Result, HRESULT>::value);
        if constexpr (std::is_void<Result>::value)
        {
            callback();
            trace.m_result = 0;
            trace.m_completed = true;
        }
        else
        {
            return trace.Complete(callback());
        }
    }

    WinUIAbiTrace(const WinUIAbiTrace&) = delete;
    WinUIAbiTrace& operator=(const WinUIAbiTrace&) = delete;

    template <typename Result>
    Result Complete(Result result) noexcept
    {
        Record(result);
        return result;
    }

    template <typename Result>
    void Record(Result result) noexcept
    {
        m_result = static_cast<uint32_t>(result);
        m_completed = true;
    }

    WinUIAbiTrace(_In_opt_ const void* object, _In_z_ PCSTR method,
        _In_opt_ const void* caller, bool isHResult) noexcept :
        m_object(reinterpret_cast<uint64_t>(object)),
        m_method(method),
        m_caller(reinterpret_cast<uint64_t>(caller)),
        m_isHResult(isHResult)
    {
        const DWORD lastError = ::GetLastError();
        m_enabled = Telemetry::IsEnabled(WINEVENT_LEVEL_VERBOSE, 0);
        if (m_enabled)
        {
            m_correlationStatus = EventActivityIdControl(EVENT_ACTIVITY_CTRL_GET_ID, &m_parent);
            if (m_correlationStatus == ERROR_SUCCESS)
            {
                m_correlationStatus = EventActivityIdControl(EVENT_ACTIVITY_CTRL_CREATE_ID, &m_invocation);
            }
            if (m_correlationStatus == ERROR_SUCCESS)
            {
                m_correlationStatus = EventActivityIdControl(EVENT_ACTIVITY_CTRL_SET_ID, &m_invocation);
                m_activitySet = m_correlationStatus == ERROR_SUCCESS;
            }
            Write(true);
        }
        ::SetLastError(lastError);
    }

    ~WinUIAbiTrace() noexcept
    {
        if (m_enabled)
        {
            const DWORD lastError = ::GetLastError();
            Write(false);
            if (m_activitySet)
            {
                // Thread activity IDs provide nesting across the MUX and MUXC DLLs.
                const ULONG status = EventActivityIdControl(EVENT_ACTIVITY_CTRL_SET_ID, &m_parent);
                if (status != ERROR_SUCCESS)
                {
                    Telemetry::AbiCallCorrelationFailure(status);
                }
            }
            ::SetLastError(lastError);
        }
    }

private:
    void Write(bool start) const noexcept
    {
        Telemetry::AbiCall(start, m_object, m_method, m_invocation, m_parent,
            static_cast<uint32_t>(start ? S_OK : m_result), m_caller,
            start ? false : m_completed, m_correlationStatus, m_isHResult);
    }

    uint64_t m_object;
    PCSTR m_method;
    uint64_t m_caller;
    bool m_enabled = false;
    bool m_activitySet = false;
    bool m_completed = false;
    bool m_isHResult = true;
    uint32_t m_result = static_cast<uint32_t>(E_UNEXPECTED);
    ULONG m_correlationStatus = ERROR_SUCCESS;
    GUID m_invocation{};
    GUID m_parent{};
};
