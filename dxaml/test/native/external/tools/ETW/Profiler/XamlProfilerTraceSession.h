// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <evntrace.h>
#include <evntcons.h>
#include <tdh.h>
#include <XamlLogging.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace Profiler {

    // Microsoft-Windows-XAML-Profiler (XamlProfilerTracing.h).
    inline constexpr GUID c_xamlProfilerProvider = { 0xb3f4d2db, 0x9f31, 0x4f20, { 0xa0, 0x4a, 0xb9, 0xb1, 0x6d, 0x59, 0x61, 0xa1 } };

    // One decoded XAML profiler event. Fields that an event doesn't carry keep their defaults.
    struct ProfilerEvent
    {
        std::wstring name;

        // WucVisual* events
        uint64_t parentVisualId = 0;
        uint64_t childVisualId = 0;
        uint64_t visualId = 0;
        uint64_t targetId = 0;
        std::wstring visualType;

        // StoryboardActivity events
        uint64_t storyboardId = 0;
        uint64_t objectAddress = 0;
        uint64_t runId = 0;
        std::wstring operation;
        std::wstring storyboardName;
        std::wstring state;
        bool isPaused = false;
        uint32_t childCount = 0;

        // GraphicsResource* events
        std::wstring resourceName;
        // Every scalar (non-array) integer, boolean and pointer field of the event (TDH integer-like in-types),
        // zero-extended, by field name; and the ETW opcode.
        std::map<std::wstring, uint64_t> numbers;
        UCHAR opcode = 0;

        bool Has(_In_z_ const wchar_t* field) const { return numbers.count(field) != 0; }
        uint64_t Number(_In_z_ const wchar_t* field) const
        {
            const auto it = numbers.find(field);
            return it != numbers.end() ? it->second : 0;
        }
    };

    namespace ProfilerTraceDetails
    {
        // Events decoded by the ETW callback, which ProcessTrace calls while it reads the log file.
        struct TraceState
        {
            std::mutex lock;
            std::vector<ProfilerEvent> events;
            std::wstring namePrefix;
            GUID provider = c_xamlProfilerProvider;
            DWORD processId = GetCurrentProcessId();
        };

        inline bool TryGetPropertyBytes(_In_ PEVENT_RECORD record, _In_z_ const wchar_t* name, std::vector<BYTE>& bytes)
        {
            bytes.clear();
            PROPERTY_DATA_DESCRIPTOR descriptor{};
            descriptor.PropertyName = reinterpret_cast<ULONGLONG>(name);
            descriptor.ArrayIndex = ULONG_MAX;
            ULONG size = 0;
            if (TdhGetPropertySize(record, 0, nullptr, 1, &descriptor, &size) != ERROR_SUCCESS || size == 0)
            {
                return false;
            }
            bytes.resize(size);
            return TdhGetProperty(record, 0, nullptr, 1, &descriptor, size, bytes.data()) == ERROR_SUCCESS;
        }

        inline void TryGetUInt64Property(_In_ PEVENT_RECORD record, _In_z_ const wchar_t* name, _Out_ uint64_t& value)
        {
            value = 0;
            std::vector<BYTE> bytes;
            if (TryGetPropertyBytes(record, name, bytes) && bytes.size() == sizeof(uint64_t))
            {
                memcpy(&value, bytes.data(), sizeof(uint64_t));
            }
        }

        inline void TryGetUInt32Property(_In_ PEVENT_RECORD record, _In_z_ const wchar_t* name, _Out_ uint32_t& value)
        {
            value = 0;
            std::vector<BYTE> bytes;
            if (TryGetPropertyBytes(record, name, bytes) && bytes.size() == sizeof(uint32_t))
            {
                memcpy(&value, bytes.data(), sizeof(uint32_t));
            }
        }

        // TraceLogging writes a bool as a 1-byte boolean or a 4-byte BOOL.
        inline void TryGetBoolProperty(_In_ PEVENT_RECORD record, _In_z_ const wchar_t* name, _Out_ bool& value)
        {
            value = false;
            std::vector<BYTE> bytes;
            if (TryGetPropertyBytes(record, name, bytes) && (bytes.size() == 1 || bytes.size() == sizeof(BOOL)))
            {
                for (BYTE b : bytes)
                {
                    value = value || (b != 0);
                }
            }
        }

        inline void TryGetStringProperty(_In_ PEVENT_RECORD record, _In_z_ const wchar_t* name, _Out_ std::wstring& value)
        {
            value.clear();
            std::vector<BYTE> bytes;
            if (TryGetPropertyBytes(record, name, bytes) && bytes.size() >= sizeof(wchar_t))
            {
                std::vector<wchar_t> buffer(bytes.size() / sizeof(wchar_t) + 1, L'\0');
                memcpy(buffer.data(), bytes.data(), (bytes.size() / sizeof(wchar_t)) * sizeof(wchar_t));
                value = buffer.data();
            }
        }

        inline void WINAPI OnEventRecord(_In_ PEVENT_RECORD record)
        {
            auto state = static_cast<TraceState*>(record->UserContext);

            if (!IsEqualGUID(record->EventHeader.ProviderId, state->provider) || record->EventHeader.ProcessId != state->processId)
            {
                return;
            }

            ULONG infoSize = 0;
            if (TdhGetEventInformation(record, 0, nullptr, nullptr, &infoSize) != ERROR_INSUFFICIENT_BUFFER)
            {
                return;
            }
            std::vector<BYTE> infoBuffer(infoSize);
            auto info = reinterpret_cast<PTRACE_EVENT_INFO>(infoBuffer.data());
            if (TdhGetEventInformation(record, 0, nullptr, info, &infoSize) != ERROR_SUCCESS)
            {
                return;
            }

            // TraceLogging event names are reported as the task name.
            const ULONG nameOffset = info->TaskNameOffset != 0 ? info->TaskNameOffset : info->EventNameOffset;
            if (nameOffset == 0)
            {
                return;
            }

            ProfilerEvent profilerEvent;
            profilerEvent.name = reinterpret_cast<const wchar_t*>(infoBuffer.data() + nameOffset);
            if (profilerEvent.name.compare(0, state->namePrefix.size(), state->namePrefix) != 0)
            {
                return;
            }

            TryGetUInt64Property(record, L"ParentVisualId", profilerEvent.parentVisualId);
            TryGetUInt64Property(record, L"ChildVisualId", profilerEvent.childVisualId);
            TryGetUInt64Property(record, L"VisualId", profilerEvent.visualId);
            TryGetUInt64Property(record, L"TargetId", profilerEvent.targetId);
            TryGetStringProperty(record, L"VisualType", profilerEvent.visualType);

            TryGetUInt64Property(record, L"StoryboardId", profilerEvent.storyboardId);
            TryGetUInt64Property(record, L"ObjectAddress", profilerEvent.objectAddress);
            TryGetUInt64Property(record, L"RunId", profilerEvent.runId);
            TryGetStringProperty(record, L"Operation", profilerEvent.operation);
            TryGetStringProperty(record, L"Name", profilerEvent.storyboardName);
            TryGetStringProperty(record, L"State", profilerEvent.state);
            TryGetBoolProperty(record, L"IsPaused", profilerEvent.isPaused);
            TryGetUInt32Property(record, L"ChildCount", profilerEvent.childCount);
            TryGetStringProperty(record, L"ResourceName", profilerEvent.resourceName);

            profilerEvent.opcode = record->EventHeader.EventDescriptor.Opcode;
            for (ULONG i = 0; i < info->TopLevelPropertyCount; ++i)
            {
                const EVENT_PROPERTY_INFO& property = info->EventPropertyInfoArray[i];
                const USHORT inType = property.nonStructType.InType;
                const bool isIntegerLike =
                    inType == TDH_INTYPE_INT8 || inType == TDH_INTYPE_UINT8 || inType == TDH_INTYPE_INT16 || inType == TDH_INTYPE_UINT16 ||
                    inType == TDH_INTYPE_INT32 || inType == TDH_INTYPE_UINT32 || inType == TDH_INTYPE_INT64 || inType == TDH_INTYPE_UINT64 ||
                    inType == TDH_INTYPE_BOOLEAN || inType == TDH_INTYPE_POINTER || inType == TDH_INTYPE_SIZET ||
                    inType == TDH_INTYPE_HEXINT32 || inType == TDH_INTYPE_HEXINT64;
                // Arrays (a count taken from another field, a fixed count or more than one element) are not scalars.
                const bool isArray = (property.Flags & (PropertyParamCount | PropertyParamFixedCount)) != 0 || property.count != 1;
                if ((property.Flags & PropertyStruct) != 0 || !isIntegerLike || isArray)
                {
                    continue;
                }
                const auto fieldName = reinterpret_cast<const wchar_t*>(infoBuffer.data() + property.NameOffset);
                std::vector<BYTE> bytes;
                if (TryGetPropertyBytes(record, fieldName, bytes) && bytes.size() <= sizeof(uint64_t))
                {
                    uint64_t value = 0;
                    memcpy(&value, bytes.data(), bytes.size());
                    profilerEvent.numbers[fieldName] = value;
                }
            }

            std::lock_guard<std::mutex> guard(state->lock);
            state->events.push_back(std::move(profilerEvent));
        }
    }

    // A private ETW session of the test process that enables the XAML profiler provider (or another provider of the
    // process, with the given level and keywords) and logs to a file. An in-process private session needs no
    // administrator rights, unlike a real-time session. The events whose name starts with the given prefix are read
    // back from the file after the session stops.
    class XamlProfilerTraceSession
    {
    public:
        explicit XamlProfilerTraceSession(_In_z_ const wchar_t* eventNamePrefix, const GUID& provider = c_xamlProfilerProvider,
            UCHAR level = TRACE_LEVEL_VERBOSE, ULONGLONG keywords = ~0ULL)
            : m_eventNamePrefix(eventNamePrefix), m_provider(provider), m_level(level), m_keywords(keywords)
        {
        }

        XamlProfilerTraceSession(const XamlProfilerTraceSession&) = delete;
        XamlProfilerTraceSession& operator=(const XamlProfilerTraceSession&) = delete;

        ~XamlProfilerTraceSession()
        {
            StopSession();
            if (!m_file.empty())
            {
                DeleteFileW(m_file.c_str());
            }
        }

        void Start()
        {
            m_name = L"XamlProfilerTest_" + std::to_wstring(GetCurrentProcessId());
            wchar_t tempPath[MAX_PATH + 1] = {};
            VERIFY_IS_GREATER_THAN(GetTempPathW(ARRAYSIZE(tempPath), tempPath), 0UL);
            m_file = std::wstring(tempPath) + m_name + L".etl";
            DeleteFileW(m_file.c_str());

            ResetProperties();
            ULONG status = StartTraceW(&m_session, m_name.c_str(), Properties());
            if (status == ERROR_ALREADY_EXISTS)
            {
                // A session left over from an earlier, interrupted run of this test in this process.
                ResetProperties();
                ControlTraceW(0, m_name.c_str(), Properties(), EVENT_TRACE_CONTROL_STOP);
                ResetProperties();
                status = StartTraceW(&m_session, m_name.c_str(), Properties());
            }
            LOG_OUTPUT(L"StartTrace for the private session returned %u.", status);
            VERIFY_ARE_EQUAL(static_cast<ULONG>(ERROR_SUCCESS), status, L"StartTrace");

            status = EnableTraceEx2(m_session, &m_provider, EVENT_CONTROL_CODE_ENABLE_PROVIDER, m_level, m_keywords, 0, c_providerCallbackTimeoutMs, nullptr);
            LOG_OUTPUT(L"EnableTraceEx2 for the provider returned %u.", status);
            VERIFY_ARE_EQUAL(static_cast<ULONG>(ERROR_SUCCESS), status, L"EnableTraceEx2");
        }

        // Stops the session and returns the matching events that the test process logged while it ran.
        std::vector<ProfilerEvent> StopAndCollect()
        {
            VERIFY_ARE_NOT_EQUAL(static_cast<TRACEHANDLE>(0), m_session, L"The session was started.");
            const StopStatus stopStatus = StopSession();
            const auto stopped = Properties();
            LOG_OUTPUT(L"Disabling the XAML profiler provider returned %u; stopping the private session returned %u (events lost %u, log buffers lost %u, buffers written %u of %u KB).",
                stopStatus.disable, stopStatus.stop, stopped->EventsLost, stopped->LogBuffersLost, stopped->BuffersWritten, stopped->BufferSize);
            VERIFY_ARE_EQUAL(static_cast<ULONG>(ERROR_SUCCESS), stopStatus.disable, L"EnableTraceEx2 (disable) returns after the provider's disable callback ran.");
            VERIFY_ARE_EQUAL(static_cast<ULONG>(ERROR_SUCCESS), stopStatus.stop, L"ControlTrace (stop)");
            VERIFY_ARE_EQUAL(0UL, stopped->EventsLost, L"The session lost no events.");
            VERIFY_ARE_EQUAL(0UL, stopped->LogBuffersLost, L"The session lost no buffers.");

            auto state = std::make_shared<ProfilerTraceDetails::TraceState>();
            state->namePrefix = m_eventNamePrefix;
            state->provider = m_provider;
            EVENT_TRACE_LOGFILEW logFile{};
            logFile.LogFileName = const_cast<LPWSTR>(m_file.c_str());
            logFile.ProcessTraceMode = PROCESS_TRACE_MODE_EVENT_RECORD;
            logFile.EventRecordCallback = &ProfilerTraceDetails::OnEventRecord;
            logFile.Context = state.get();
            TRACEHANDLE trace = OpenTraceW(&logFile);
            VERIFY_ARE_NOT_EQUAL(static_cast<TRACEHANDLE>(INVALID_PROCESSTRACE_HANDLE), trace, L"OpenTrace on the log file");
            auto closeTrace = wil::scope_exit([trace]() { CloseTrace(trace); });

            // Reading a log file is synchronous: ProcessTrace returns after the last event.
            VERIFY_ARE_EQUAL(static_cast<ULONG>(ERROR_SUCCESS), ProcessTrace(&trace, 1, nullptr, nullptr));

            std::lock_guard<std::mutex> guard(state->lock);
            return state->events;
        }

    private:
        // The product's profiler state (XamlProfilerTracing::IsProfilerEnabled) only changes in the provider callback,
        // so enabling and disabling wait for it.
        static constexpr ULONG c_providerCallbackTimeoutMs = 10000;

        struct StopStatus
        {
            ULONG disable = ERROR_SUCCESS;
            ULONG stop = ERROR_SUCCESS;
        };

        // Disables the provider, waiting for its disable callback, and stops the session; the stopped session's
        // statistics are left in Properties(). It doesn't throw, so it is safe in destructors and failure paths.
        StopStatus StopSession() noexcept
        {
            StopStatus status;
            if (m_session != 0)
            {
                status.disable = EnableTraceEx2(m_session, &m_provider, EVENT_CONTROL_CODE_DISABLE_PROVIDER, 0, 0, 0, c_providerCallbackTimeoutMs, nullptr);
                ResetProperties();
                status.stop = ControlTraceW(m_session, nullptr, Properties(), EVENT_TRACE_CONTROL_STOP);
                m_session = 0;
            }
            return status;
        }

        EVENT_TRACE_PROPERTIES* Properties()
        {
            return reinterpret_cast<EVENT_TRACE_PROPERTIES*>(m_properties.data());
        }

        void ResetProperties()
        {
            const ULONG nameBytes = static_cast<ULONG>((m_name.size() + 1) * sizeof(wchar_t));
            const ULONG fileBytes = static_cast<ULONG>((m_file.size() + 1) * sizeof(wchar_t));
            const ULONG size = static_cast<ULONG>(sizeof(EVENT_TRACE_PROPERTIES)) + nameBytes + fileBytes;
            m_properties.assign(size, 0);
            auto properties = Properties();
            properties->Wnode.BufferSize = size;
            properties->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
            properties->Wnode.ClientContext = 1; // QueryPerformanceCounter timestamps
            properties->Wnode.Guid = m_provider;
            // By default the session gets a few small buffers. A burst of events fills them faster than ETW writes them to the
            // file, and ETW then drops events. These buffers hold everything that a test logs, so that no event depends on how
            // fast ETW writes.
            properties->BufferSize = 64; // KB
            properties->MinimumBuffers = 64;
            properties->MaximumBuffers = 128;
            properties->LogFileMode = EVENT_TRACE_PRIVATE_LOGGER_MODE | EVENT_TRACE_PRIVATE_IN_PROC | EVENT_TRACE_FILE_MODE_SEQUENTIAL;
            properties->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
            properties->LogFileNameOffset = sizeof(EVENT_TRACE_PROPERTIES) + nameBytes;
            memcpy(m_properties.data() + properties->LogFileNameOffset, m_file.c_str(), fileBytes);
        }

        std::wstring m_eventNamePrefix;
        GUID m_provider;
        UCHAR m_level;
        ULONGLONG m_keywords;
        std::vector<BYTE> m_properties;
        std::wstring m_name;
        std::wstring m_file;
        TRACEHANDLE m_session = 0;
    };

} } } } } } }
