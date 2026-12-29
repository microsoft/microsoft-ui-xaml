// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ETWWaiterServerHelper.h"
#include <wexassert.h>
#include <algorithm>
#include <atomic>
#include <cwctype>
#include <regex>
#include <thread>
#include <oleauto.h>

using namespace WEX::Common;
using namespace WEX::TestExecution;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Etw::Processor;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Common {

    namespace
    {
        // Waits for a TraceLogging event by its task name and payload.
        //
        // EtwWaiter decodes every event of the provider to find the one it waits for, including the events from XAML's ETW
        // manifest. Windows has its own manifest for the same provider GUID installed, for the system XAML, and it describes
        // some events differently: WinUI writes event 64 (FrameInfo) for every frame with 4 bytes, but the installed manifest
        // describes 16. A frame drawn during the wait therefore made the wait fail with ERROR_EVT_INVALID_EVENT_DATA.
        // TraceLogging events describe themselves, so this waiter skips all others without decoding them.
        class TraceLoggingWaiter : public Waiter
        {
        public:
            using Conditions = std::vector<std::pair<std::wstring, std::wstring>>;

            // Splits criteria like "@MethodName='Window_Hide' and @HR=0" into property names and values. Returns false if they
            // use anything else than equality and 'and'.
            static bool TryParseCriteria(const std::wstring& criteria, Conditions& conditions)
            {
                static const std::wregex condition(LR"(\s*@(\w+)\s*=\s*(?:'([^']*)'|(\d+))\s*(and\s+(?=@)|$))", std::regex_constants::icase);
                auto position = criteria.cbegin();
                std::wsmatch match;
                while (position != criteria.cend())
                {
                    if (!std::regex_search(position, criteria.cend(), match, condition, std::regex_constants::match_continuous))
                    {
                        return false;
                    }
                    conditions.emplace_back(match[1].str(), match[2].matched ? match[2].str() : match[3].str());
                    position = match[0].second;
                }
                return true;
            }

            TraceLoggingWaiter(GUID providerGuid, const wchar_t* taskName, Conditions conditions)
                : m_providerGuid(providerGuid)
                , m_taskName(taskName)
                , m_conditions(std::move(conditions))
            {
                static std::atomic<unsigned int> s_sessionCounter{ 0 };
                const auto sessionName = L"XamlTraceLoggingWaiter" + std::to_wstring(::GetCurrentProcessId()) + L"_" + std::to_wstring(++s_sessionCounter);

                m_consumer = std::make_unique<EtwRealtimeConsumer>(sessionName.c_str());
                m_consumer->SetEventRecordCallback([](PEVENT_RECORD record)
                {
                    static_cast<TraceLoggingWaiter*>(record->UserContext)->OnEvent(record);
                }, this);

                m_status = m_consumer->EnableProvider(m_providerGuid);
                if (SUCCEEDED(m_status))
                {
                    m_status = m_consumer->OpenTraceW();
                }
                if (SUCCEEDED(m_status))
                {
                    // ProcessTrace blocks until the trace is closed.
                    m_processingThread = std::thread([this]() { m_consumer->ProcessTrace(); });
                }
            }

            ~TraceLoggingWaiter() override
            {
                if (m_processingThread.joinable())
                {
                    m_consumer->CloseTrace();
                    m_processingThread.join();
                }
                m_consumer->DisableProvider(m_providerGuid);
            }

            TraceLoggingWaiter(const TraceLoggingWaiter&) = delete;
            TraceLoggingWaiter& operator=(const TraceLoggingWaiter&) = delete;

            HRESULT Wait(unsigned int timeoutMs) override
            {
                if (FAILED(m_status))
                {
                    return m_status;
                }

                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
                do
                {
                    // The session delivers its events when a buffer is full or flushed.
                    m_consumer->Flush();
                    if (m_received.WaitForNoThrow(std::chrono::milliseconds(50)))
                    {
                        return S_OK;
                    }
                } while (std::chrono::steady_clock::now() < deadline);

                return HRESULT_FROM_WIN32(WAIT_TIMEOUT);
            }

            void Reset() override
            {
                m_received.Reset();
            }

        private:
            void OnEvent(PEVENT_RECORD record)
            {
                if (IsEqualGUID(record->EventHeader.ProviderId, m_providerGuid) && IsTraceLoggingEvent(record))
                {
                    const auto event = EtwEvent::FromEventRecord(record);
                    if (SUCCEEDED(event.GetStatus())
                        && m_taskName == reinterpret_cast<const wchar_t*>(event.GetTaskName())
                        && std::all_of(m_conditions.begin(), m_conditions.end(), [&event](const auto& condition) { return HasValue(event, condition.first, condition.second); }))
                    {
                        m_received.Set();
                    }
                }
            }

            static bool HasValue(const EtwEvent& event, const std::wstring& property, const std::wstring& expected)
            {
                VARIANT value;
                ::VariantInit(&value);
                bool matches = false;
                if (SUCCEEDED(event.GetPayloadProperty(property.c_str(), value)))
                {
                    if (value.vt == VT_BOOL)
                    {
                        matches = value.boolVal ? (expected == L"1" || expected == L"true") : (expected == L"0" || expected == L"false");
                    }
                    else if (SUCCEEDED(::VariantChangeType(&value, &value, 0, VT_BSTR)))
                    {
                        matches = expected == (value.bstrVal ? value.bstrVal : L"");
                    }
                }
                ::VariantClear(&value);
                return matches;
            }

            static bool IsTraceLoggingEvent(const EVENT_RECORD* record)
            {
                return std::any_of(record->ExtendedData, record->ExtendedData + record->ExtendedDataCount, [](const EVENT_HEADER_EXTENDED_DATA_ITEM& item)
                {
                    return item.ExtType == EVENT_HEADER_EXT_TYPE_EVENT_SCHEMA_TL;
                });
            }

            const GUID m_providerGuid;
            const std::wstring m_taskName;
            const Conditions m_conditions;
            Event m_received{ EventOptions::ManualReset, L"TraceLoggingWaiterReceived" };
            std::unique_ptr<EtwRealtimeConsumer> m_consumer;
            std::thread m_processingThread;
        };

        Waiter* CreateTaskNameWaiter(GUID providerGuid, const wchar_t* taskName, const wchar_t* payloadCriteria)
        {
            TraceLoggingWaiter::Conditions conditions;
            if (TraceLoggingWaiter::TryParseCriteria(payloadCriteria, conditions))
            {
                return new TraceLoggingWaiter(providerGuid, taskName, std::move(conditions));
            }
            return new EtwWaiter(providerGuid, taskName, payloadCriteria);
        }
    }
    std::map<ETWWaiterKey, std::unique_ptr<Waiter>> ETWWaiterServerHelper::s_WaiterMap;
    
    void ETWWaiterServerHelper::Start(GUID providerGuid, unsigned long eventId)
    {
        ETWWaiterKey key(providerGuid, eventId);
        if (AddKeyValue(&key, new EtwWaiter(providerGuid, eventId)) == true)
        {
            LOG_OUTPUT(L"Event %d has already been enabled.", eventId);
        }
    }

    void ETWWaiterServerHelper::StartWithTaskName(GUID providerGuid, const wchar_t* taskName)
    {
        ETWWaiterKey key(providerGuid, taskName);
        if (AddKeyValue(&key, CreateTaskNameWaiter(providerGuid, taskName, L"")) == true)
        {
            LOG_OUTPUT(L"Event with TaskName %ls has already been enabled.", taskName);
        }
    }

    void ETWWaiterServerHelper::StartWithTaskNameAndPayload(GUID providerGuid, const wchar_t* taskName, const wchar_t* payloadCriteria)
    {
        ETWWaiterKey key(providerGuid, taskName);
        if (AddKeyValue(&key, CreateTaskNameWaiter(providerGuid, taskName, payloadCriteria)))
        {
            LOG_OUTPUT(L"Event with TaskName %ls has already been enabled.", taskName);
        }
    }

    //returns true if key already existed in map
    // not going to throw exception if true, just remove and recreate a new ETWWaiter object
    bool ETWWaiterServerHelper::AddKeyValue(ETWWaiterKey* key, Waiter* waiter)
    {
        bool keyAlreadyEnabled = false;
        if (s_WaiterMap.find(*key) != s_WaiterMap.end())
        {
            keyAlreadyEnabled = true;
            s_WaiterMap.erase(*key);
        }
        std::unique_ptr<Waiter> spWaiter(waiter);
        s_WaiterMap[*key] = std::move(spWaiter);
        return keyAlreadyEnabled;
    }

    void ETWWaiterServerHelper::StartWithPayloadMatch(GUID providerGuid, unsigned long eventId, const wchar_t* payloadCriteria)
    {
        ETWWaiterKey key(providerGuid, eventId);
        if(s_WaiterMap.find(key) != s_WaiterMap.end())
        {
            LOG_OUTPUT(L"Event %d has already been enabled.", eventId);
            s_WaiterMap.erase(key);
        }
        
        std::unique_ptr<Waiter> spWaiter(new EtwWaiter(providerGuid, eventId, payloadCriteria));
        s_WaiterMap[key] = std::move(spWaiter);
    }

    void ETWWaiterServerHelper::Wait(GUID providerGuid, unsigned long eventId, unsigned int timeoutMs)
    {
        ETWWaiterKey key(providerGuid, eventId);
        WaitForKey(&key, timeoutMs);
    }

    void ETWWaiterServerHelper::WaitForTaskName(GUID providerGuid, const wchar_t* taskName, unsigned int timeoutMs)
    {
        ETWWaiterKey key(providerGuid, taskName);
        WaitForKey(&key, timeoutMs);
    }

    void ETWWaiterServerHelper::WaitForKey(ETWWaiterKey* key, unsigned int timeoutMs)
    {
        LogThrow_IfFailedWithMessage(s_WaiterMap[*key]->Wait(timeoutMs), L"ETW event waiter failed.");
        LOG_OUTPUT(L"Wait succeeded.");
        s_WaiterMap[*key]->Reset();
    }

    void ETWWaiterServerHelper::Stop(GUID providerGuid, unsigned long eventId)
    {
        ETWWaiterKey key(providerGuid, eventId);
        if (StopForKey(&key) == false)
        {
            LOG_OUTPUT(L"Test is trying to stop a nonexistent event %d.", eventId);
        }
    }

    void ETWWaiterServerHelper::StopTaskName(GUID providerGuid, const wchar_t* taskName)
    {
        ETWWaiterKey key(providerGuid, taskName);
        if (StopForKey(&key) == false)
        {
            LOG_OUTPUT(L"Test is trying to stop a nonexistent event with TaskName %ls", taskName);
        }
    }

    //returns true if event was found and stopped
    bool ETWWaiterServerHelper::StopForKey(ETWWaiterKey* key)
    {
        if (s_WaiterMap.find(*key) != s_WaiterMap.end())
        {
            s_WaiterMap.erase(*key);
            return true;
        }
        return false;
    }

    void ETWWaiterServerHelper::GetActiveWaiterCount(unsigned int *waiterCount)
    {
        *waiterCount =  static_cast<unsigned int>(s_WaiterMap.size());
    }
    }
} } } } 
