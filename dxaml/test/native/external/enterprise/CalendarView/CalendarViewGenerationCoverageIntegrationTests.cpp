// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include "CalendarViewGenerationCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include "CalendarHelper.h"
#include <wmistr.h>
#include <evntrace.h>
#include <evntcons.h>
#include <tdh.h>
#include <algorithm>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::CalendarHelper;
using namespace test_infra;

#pragma comment(lib, "tdh.lib")

namespace
{
    using DateTime = ::Windows::Foundation::DateTime;
    using DayItemChangingHandler = ::Windows::Foundation::TypedEventHandler<xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^>;

    // IID of the public ICalendarViewDayItemChangingEventArgs interface, from the Microsoft.UI.Xaml.Controls metadata.
    const GUID c_iidICalendarViewDayItemChangingEventArgs = { 0xE894FE7F, 0x12F6, 0x5B1A, { 0x88, 0xA2, 0xA9, 0x67, 0x64, 0xC1, 0x27, 0x3F } };

    // Month view of May 2021 inside a range that starts on March 1st 2021, so item index = days since March 1st.
    const int c_firstYear = 2021;
    const int c_firstMonth = 3;

    // Must run on the UI thread.
    xaml_controls::CalendarView^ CreatePinnedCalendarView()
    {
        auto calendarView = ref new xaml_controls::CalendarView();
        calendarView->Language = L"en-US";
        calendarView->CalendarIdentifier = ::Windows::Globalization::CalendarIdentifiers::Gregorian;
        calendarView->FirstDayOfWeek = ::Windows::Globalization::DayOfWeek::Sunday;
        calendarView->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        calendarView->VerticalAlignment = xaml::VerticalAlignment::Top;
        calendarView->MinDate = MakeEnUsGregorianDate(c_firstYear, c_firstMonth, 1);
        calendarView->MaxDate = MakeEnUsGregorianDate(2022, 12, 31);
        calendarView->SetDisplayDate(MakeEnUsGregorianDate(2021, 5, 12));
        return calendarView;
    }

    int IndexOfDate(int year, int month, int day)
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(MakeEnUsGregorianDate(c_firstYear, c_firstMonth, 1));
        const DateTime target = MakeEnUsGregorianDate(year, month, day);
        int index = 0;
        while (!IsSameEnUsGregorianDay(calendar->GetDateTime(), target))
        {
            calendar->AddDays(1);
            ++index;
        }
        return index;
    }

    // Must run on the UI thread.
    xaml_controls::IItemContainerMapping^ GetMonthPanelMapping(xaml_controls::CalendarView^ calendarView)
    {
        auto panel = safe_cast<xaml_primitives::CalendarPanel^>(GetTemplateChild(calendarView, L"MonthViewPanel"));
        VERIFY_IS_NOT_NULL(panel);
        auto mapping = dynamic_cast<xaml_controls::IItemContainerMapping^>(panel);
        VERIFY_IS_NOT_NULL(mapping);
        return mapping;
    }

    DateTime GetBoxedDate(Platform::Object^ item)
    {
        auto box = dynamic_cast<Platform::IBox<DateTime>^>(item);
        VERIFY_IS_NOT_NULL(box);
        return box != nullptr ? box->Value : DateTime{};
    }

    struct WeekLayout
    {
        int sameRowPairs = 0;
        int sameColumnPairs = 0;
    };

    // Must run on the UI thread. Compares the positions of the consecutive days Sunday May 9th .. Saturday May 15th 2021.
    WeekLayout GetWeekLayout(xaml_controls::IItemContainerMapping^ mapping, xaml::UIElement^ panel)
    {
        WeekLayout layout;
        const int first = IndexOfDate(2021, 5, 9);
        ::Windows::Foundation::Point previous{};
        for (int index = first; index < first + 7; ++index)
        {
            auto container = safe_cast<xaml::UIElement^>(mapping->ContainerFromIndex(index));
            VERIFY_IS_NOT_NULL(container);
            const auto position = container->TransformToVisual(panel)->TransformPoint(::Windows::Foundation::Point(0, 0));
            if (index > first)
            {
                if (std::abs(position.Y - previous.Y) < 0.5 && position.X > previous.X)
                {
                    ++layout.sameRowPairs;
                }
                if (std::abs(position.X - previous.X) < 0.5 && position.Y > previous.Y)
                {
                    ++layout.sameColumnPairs;
                }
            }
            previous = position;
        }
        LOG_OUTPUT(L"Consecutive days: %d pairs side by side in a row, %d pairs stacked in a column", layout.sameRowPairs, layout.sameColumnPairs);
        return layout;
    }

    // Must run on the UI thread.
    int CountRealizedContainers(xaml_controls::IItemContainerMapping^ mapping, int itemCount)
    {
        int realized = 0;
        for (int index = 0; index < itemCount; ++index)
        {
            if (mapping->ContainerFromIndex(index) != nullptr)
            {
                ++realized;
            }
        }
        return realized;
    }

    // Must run on the UI thread. The realized day container with the lowest index that is inside the viewport of the
    // month view ScrollViewer, i.e. the leading visible day.
    int GetLeadingVisibleIndex(xaml_controls::IItemContainerMapping^ mapping, xaml_controls::ScrollViewer^ scrollViewer, int itemCount)
    {
        const double viewportWidth = scrollViewer->ViewportWidth;
        const double viewportHeight = scrollViewer->ViewportHeight;
        LOG_OUTPUT(L"Month view: offset (%.1f, %.1f), viewport %.1f x %.1f, extent %.1f x %.1f",
            scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset, viewportWidth, viewportHeight, scrollViewer->ExtentWidth, scrollViewer->ExtentHeight);
        for (int index = 0; index < itemCount; ++index)
        {
            auto container = dynamic_cast<xaml_controls::CalendarViewDayItem^>(mapping->ContainerFromIndex(index));
            if (container == nullptr || container->Visibility != xaml::Visibility::Visible)
            {
                continue;
            }
            const auto bounds = container->TransformToVisual(scrollViewer)->TransformBounds(
                ::Windows::Foundation::Rect(0, 0, static_cast<float>(container->ActualWidth), static_cast<float>(container->ActualHeight)));
            if (bounds.X + bounds.Width > 0.5 && bounds.X < viewportWidth - 0.5 && bounds.Y + bounds.Height > 0.5 && bounds.Y < viewportHeight - 0.5)
            {
                LOG_OUTPUT(L"Leading visible day: index %d, %s, at (%.1f, %.1f)", index,
                    FormatEnUsGregorian(L"shortdate", container->Date)->Data(), bounds.X, bounds.Y);
                return index;
            }
        }
        LOG_OUTPUT(L"No visible day container.");
        return -1;
    }

    // One XamlTelemetry PublicApiCall event. Every traced public API call writes a start event (IsStart true, HR 0) and a
    // stop event (IsStart false) with the call's result, both with the address of the called object.
    struct PublicApiCallRecord
    {
        std::string methodName;
        uint64_t objectPointer = 0;
        uint32_t hr = 0;
        bool isStart = false;
    };

    // A private, in-process ETW session that writes the XAML provider's events to a file; the PublicApiCall events are
    // read from the file once the session stops. A file session does not drop events the way a real-time consumer can,
    // and a private in-process session needs no elevation.
    class PublicApiCallFileTrace
    {
    public:
        PublicApiCallFileTrace()
        {
            static LONG s_sessionCounter = 0;
            const LONG counter = ::InterlockedIncrement(&s_sessionCounter);
            m_sessionName = L"MuxCalendarViewPublicApiCall" + std::to_wstring(::GetCurrentProcessId()) + L"_" + std::to_wstring(counter);
            wchar_t tempPath[MAX_PATH] = {};
            ::GetTempPathW(MAX_PATH, tempPath);
            m_fileName = std::wstring(tempPath) + m_sessionName + L".etl";

            const size_t nameBytes = (m_sessionName.size() + 1) * sizeof(wchar_t);
            const size_t fileBytes = (m_fileName.size() + 1) * sizeof(wchar_t);
            m_properties.assign(sizeof(EVENT_TRACE_PROPERTIES) + nameBytes + fileBytes, 0);
            auto properties = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(m_properties.data());
            properties->Wnode.BufferSize = static_cast<ULONG>(m_properties.size());
            properties->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
            properties->Wnode.ClientContext = 1; // QueryPerformanceCounter time stamps
            properties->Wnode.Guid = WINDOWS_UI_XAML_ETW_PROVIDER; // a private session is tied to its provider
            // A scenario writes ~40k PublicApiCall events (~4 MB) in bursts; up to 64 MB of buffers absorb a burst while the
            // session writes to the file.
            properties->BufferSize = 1024; // KB
            properties->MinimumBuffers = 8;
            properties->MaximumBuffers = 64;
            properties->LogFileMode = EVENT_TRACE_PRIVATE_LOGGER_MODE | EVENT_TRACE_PRIVATE_IN_PROC | EVENT_TRACE_FILE_MODE_SEQUENTIAL;
            properties->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
            properties->LogFileNameOffset = static_cast<ULONG>(sizeof(EVENT_TRACE_PROPERTIES) + nameBytes);
            memcpy(m_properties.data() + properties->LogFileNameOffset, m_fileName.c_str(), fileBytes);

            ULONG status = ::StartTraceW(&m_session, m_sessionName.c_str(), properties);
            if (status != ERROR_SUCCESS)
            {
                LOG_OUTPUT(L"StartTrace (private, in-process) failed with %u", status);
                m_session = 0;
                return;
            }
            // The generated wrappers write PublicApiCall only while the provider's ApiFunctionCallStart/Stop events are
            // enabled, so enable the provider with their keyword and a level that includes theirs.
            status = ::EnableTraceEx2(m_session, &WINDOWS_UI_XAML_ETW_PROVIDER, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                0xFF, ApiFunctionCallStart.Keyword | ApiFunctionCallStop.Keyword, 0, 0, nullptr);
            if (status != ERROR_SUCCESS)
            {
                LOG_OUTPUT(L"EnableTraceEx2 failed with %u", status);
                StopSession();
                return;
            }
            m_running = true;
        }

        ~PublicApiCallFileTrace()
        {
            StopSession();
            ::DeleteFileW(m_fileName.c_str());
        }

        bool IsRunning() const { return m_running; }

        // Events the session could not write (known after StopAndRead).
        ULONG EventsLost() const { return m_eventsLost; }

        // Stops the session and reads its PublicApiCall events, in the order they were written.
        std::vector<PublicApiCallRecord> StopAndRead()
        {
            StopSession();
            std::vector<PublicApiCallRecord> records;
            EVENT_TRACE_LOGFILEW logFile{};
            logFile.LogFileName = const_cast<LPWSTR>(m_fileName.c_str());
            logFile.ProcessTraceMode = PROCESS_TRACE_MODE_EVENT_RECORD;
            logFile.EventRecordCallback = &PublicApiCallFileTrace::OnEventRecord;
            logFile.Context = &records;
            TRACEHANDLE consumer = ::OpenTraceW(&logFile);
            if (consumer == static_cast<TRACEHANDLE>(-1))
            {
                LOG_OUTPUT(L"OpenTrace failed with %u", ::GetLastError());
                return records;
            }
            const ULONG status = ::ProcessTrace(&consumer, 1, nullptr, nullptr);
            ::CloseTrace(consumer);
            LOG_OUTPUT(L"Read %u PublicApiCall events (ProcessTrace %u, %u events lost)", static_cast<unsigned int>(records.size()), status, m_eventsLost);
            return records;
        }

        PublicApiCallFileTrace(const PublicApiCallFileTrace&) = delete;
        PublicApiCallFileTrace& operator=(const PublicApiCallFileTrace&) = delete;
        PublicApiCallFileTrace(PublicApiCallFileTrace&&) = delete;
        PublicApiCallFileTrace& operator=(PublicApiCallFileTrace&&) = delete;

    private:
        // Must not throw.
        void StopSession()
        {
            m_running = false;
            if (m_session != 0)
            {
                auto properties = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(m_properties.data());
                properties->Wnode.BufferSize = static_cast<ULONG>(m_properties.size());
                if (::ControlTraceW(m_session, nullptr, properties, EVENT_TRACE_CONTROL_STOP) == ERROR_SUCCESS)
                {
                    m_eventsLost = properties->EventsLost;
                }
                m_session = 0;
            }
        }

        static bool ReadProperty(PEVENT_RECORD record, const wchar_t* name, std::vector<BYTE>& value)
        {
            PROPERTY_DATA_DESCRIPTOR descriptor{};
            descriptor.PropertyName = reinterpret_cast<ULONGLONG>(name);
            descriptor.ArrayIndex = ULONG_MAX;
            ULONG size = 0;
            if (::TdhGetPropertySize(record, 0, nullptr, 1, &descriptor, &size) != ERROR_SUCCESS || size == 0)
            {
                return false;
            }
            value.assign(size, 0);
            return ::TdhGetProperty(record, 0, nullptr, 1, &descriptor, size, value.data()) == ERROR_SUCCESS;
        }

        // Runs inside ProcessTrace on the test thread; must not throw.
        static void WINAPI OnEventRecord(PEVENT_RECORD record)
        {
            try
            {
                if (!::IsEqualGUID(record->EventHeader.ProviderId, WINDOWS_UI_XAML_ETW_PROVIDER))
                {
                    return;
                }
                ULONG size = 0;
                if (::TdhGetEventInformation(record, 0, nullptr, nullptr, &size) != ERROR_INSUFFICIENT_BUFFER)
                {
                    return;
                }
                std::vector<BYTE> buffer(size);
                auto info = reinterpret_cast<PTRACE_EVENT_INFO>(buffer.data());
                if (::TdhGetEventInformation(record, 0, nullptr, info, &size) != ERROR_SUCCESS || info->TaskNameOffset == 0 ||
                    std::wcscmp(reinterpret_cast<const wchar_t*>(buffer.data() + info->TaskNameOffset), L"PublicApiCall") != 0)
                {
                    return;
                }

                std::vector<BYTE> isStart, objectPointer, methodName, hr;
                if (!ReadProperty(record, L"IsStart", isStart) || !ReadProperty(record, L"ObjectPointer", objectPointer) ||
                    !ReadProperty(record, L"MethodName", methodName) || !ReadProperty(record, L"HR", hr) ||
                    objectPointer.size() != sizeof(uint64_t) || hr.size() != sizeof(uint32_t))
                {
                    return;
                }
                PublicApiCallRecord call;
                call.isStart = std::any_of(isStart.begin(), isStart.end(), [](BYTE b) { return b != 0; });
                memcpy(&call.objectPointer, objectPointer.data(), sizeof(uint64_t));
                memcpy(&call.hr, hr.data(), sizeof(uint32_t));
                call.methodName.assign(reinterpret_cast<const char*>(methodName.data()),
                    strnlen(reinterpret_cast<const char*>(methodName.data()), methodName.size()));
                static_cast<std::vector<PublicApiCallRecord>*>(record->UserContext)->push_back(std::move(call));
            }
            catch (...)
            {
            }
        }

        std::wstring m_sessionName;
        std::wstring m_fileName;
        std::vector<BYTE> m_properties;
        TRACEHANDLE m_session = 0;
        ULONG m_eventsLost = 0;
        bool m_running = false;
    };

    // True if the records hold a start event (HR 0) of methodName and, after it, the stop event of the same object with
    // the given HR. Logs the events of that method.
    bool HasTracedCall(const std::vector<PublicApiCallRecord>& records, const char* methodName, HRESULT hr)
    {
        const auto expectedHr = static_cast<uint32_t>(hr);
        bool found = false;
        for (size_t start = 0; start < records.size() && !found; ++start)
        {
            const auto& startRecord = records[start];
            if (!startRecord.isStart || startRecord.hr != 0 || startRecord.methodName != methodName)
            {
                continue;
            }
            for (size_t stop = start + 1; stop < records.size(); ++stop)
            {
                const auto& stopRecord = records[stop];
                if (!stopRecord.isStart && stopRecord.objectPointer == startRecord.objectPointer && stopRecord.methodName == methodName)
                {
                    found = stopRecord.hr == expectedHr;
                    break; // the stop event of this call
                }
            }
        }
        int starts = 0;
        int stops = 0;
        for (const auto& record : records)
        {
            if (record.methodName == methodName)
            {
                ++(record.isStart ? starts : stops);
            }
        }
        LOG_OUTPUT(L"%S: %d start and %d stop events; start + stop (HR 0x%08X) of one call: %s", methodName, starts, stops, expectedHr,
            found ? L"observed" : L"NOT observed");
        return found;
    }

    // A traced call the scenarios never make: written right after a session starts, it proves the session records events.
    const char* const c_canaryMethod = "CalendarView_SetYearDecadeDisplayDimensions";

    // Must run on the test thread, after the session started.
    void WriteCanaryCall()
    {
        RunOnUIThread([]()
        {
            auto calendarView = ref new xaml_controls::CalendarView();
            calendarView->SetYearDecadeDisplayDimensions(4, 4);
        });
    }

    enum class RegistrationKind
    {
        Callback,
        PhasedCallback,
        NullCallback,
    };

    // State shared by value with the CalendarViewDayItemChanging handlers.
    struct RegistrationState
    {
        RegistrationKind kind = RegistrationKind::Callback;
        DateTime triggerDate{};
        bool armed = false;
        unsigned int registrations = 0;
        HRESULT registrationResult = S_OK;
        std::vector<unsigned int> callbackPhases;
        std::shared_ptr<Event> callbackEvent = std::make_shared<Event>();
    };

    const unsigned int c_requestedPhase = 3;
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarView {

    bool CalendarViewGenerationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CalendarViewGenerationCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CalendarViewGenerationCoverageIntegrationTests::VerifyCalendarPanelItemContainerMappingRoundTrip()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::CalendarView^ calendarView = nullptr;
        RunOnUIThread([&]()
        {
            calendarView = CreatePinnedCalendarView();
            TestServices::WindowHelper->WindowContent = calendarView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto mapping = GetMonthPanelMapping(calendarView);
            const int index = IndexOfDate(2021, 5, 12);
            LOG_OUTPUT(L"May 12th 2021 is item %d (days since March 1st 2021).", index);

            auto container = safe_cast<xaml_controls::CalendarViewDayItem^>(mapping->ContainerFromIndex(index));
            VERIFY_IS_NOT_NULL(container);
            VERIFY_IS_TRUE(IsSameEnUsGregorianDay(MakeEnUsGregorianDate(2021, 5, 12), container->Date));
            VERIFY_ARE_EQUAL(index, mapping->IndexFromContainer(container));

            LOG_OUTPUT(L"The item of a day container is its date.");
            auto item = mapping->ItemFromContainer(container);
            VERIFY_IS_TRUE(IsSameEnUsGregorianDay(container->Date, GetBoxedDate(item)));

            LOG_OUTPUT(L"ContainerFromItem finds the container from its item and from another box of the same date.");
            VERIFY_IS_TRUE(AreSameObject(container, mapping->ContainerFromItem(item)));
            auto sameDate = ::Windows::Foundation::PropertyValue::CreateDateTime(GetBoxedDate(item));
            VERIFY_IS_TRUE(AreSameObject(container, mapping->ContainerFromItem(sameDate)));

            LOG_OUTPUT(L"A neighbouring date maps to the neighbouring container.");
            auto nextContainer = safe_cast<xaml_controls::CalendarViewDayItem^>(mapping->ContainerFromIndex(index + 1));
            VERIFY_IS_NOT_NULL(nextContainer);
            auto nextDate = ::Windows::Foundation::PropertyValue::CreateDateTime(MakeEnUsGregorianDate(2021, 5, 13));
            VERIFY_IS_TRUE(AreSameObject(nextContainer, mapping->ContainerFromItem(mapping->ItemFromContainer(nextContainer))));
            VERIFY_IS_TRUE(AreSameObject(nextContainer, mapping->ContainerFromItem(nextDate)));

            LOG_OUTPUT(L"A date far outside the realized range and a null item have no container.");
            const int farIndex = IndexOfDate(2022, 12, 20);
            VERIFY_IS_NULL(mapping->ContainerFromIndex(farIndex));
            auto farDate = ::Windows::Foundation::PropertyValue::CreateDateTime(MakeEnUsGregorianDate(2022, 12, 20));
            VERIFY_IS_NULL(mapping->ContainerFromItem(farDate));
            VERIFY_IS_NULL(mapping->ContainerFromItem(nullptr));
        });
    }

    void CalendarViewGenerationCoverageIntegrationTests::VerifyCalendarPanelInternalLayoutPropertiesViaSetterProperty()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::CalendarView^ calendarView = nullptr;
        xaml_primitives::CalendarPanel^ panel = nullptr;
        xaml_controls::IItemContainerMapping^ mapping = nullptr;
        xaml::DependencyProperty^ orientationProperty = nullptr;
        xaml::DependencyProperty^ cacheLengthProperty = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        int leadingBefore = -1;
        RunOnUIThread([&]()
        {
            calendarView = CreatePinnedCalendarView();
            TestServices::WindowHelper->WindowContent = calendarView;

            // CalendarPanel has no public Orientation/CacheLength accessors; a Setter resolves them by name.
            auto style = safe_cast<xaml::Style^>(xaml_markup::XamlReader::Load(
                L"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='CalendarPanel'>"
                L"  <Setter Property='Orientation' Value='Vertical'/>"
                L"  <Setter Property='CacheLength' Value='0'/>"
                L"</Style>"));
            orientationProperty = safe_cast<xaml::Setter^>(style->Setters->GetAt(0))->Property;
            cacheLengthProperty = safe_cast<xaml::Setter^>(style->Setters->GetAt(1))->Property;
            VERIFY_IS_NOT_NULL(orientationProperty);
            VERIFY_IS_NOT_NULL(cacheLengthProperty);
        });
        // A failed VERIFY inside RunOnUIThread only ends that callback; stop here instead of using missing objects later.
        VERIFY_IS_NOT_NULL(calendarView);
        VERIFY_IS_NOT_NULL(orientationProperty);
        VERIFY_IS_NOT_NULL(cacheLengthProperty);
        TestServices::WindowHelper->WaitForIdle();

        const int itemCount = IndexOfDate(2022, 12, 31) + 1;
        RunOnUIThread([&]()
        {
            panel = safe_cast<xaml_primitives::CalendarPanel^>(GetTemplateChild(calendarView, L"MonthViewPanel"));
            VERIFY_IS_NOT_NULL(panel);
            mapping = GetMonthPanelMapping(calendarView);

            LOG_OUTPUT(L"CalendarView stacks the month view horizontally: a week is one row.");
            VERIFY_ARE_EQUAL(xaml_controls::Orientation::Horizontal, safe_cast<xaml_controls::Orientation>(panel->GetValue(orientationProperty)));
            auto layout = GetWeekLayout(mapping, panel);
            VERIFY_ARE_EQUAL(6, layout.sameRowPairs);
            VERIFY_ARE_EQUAL(0, layout.sameColumnPairs);

            // Like a CalendarView template whose month view can scroll in both directions: with the vertical orientation the
            // panel then virtualizes and scrolls horizontally.
            scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(GetTemplateChild(calendarView, L"MonthViewScrollViewer"));
            VERIFY_IS_NOT_NULL(scrollViewer);
            scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Enabled;
            scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        });
        VERIFY_IS_NOT_NULL(panel);
        VERIFY_IS_NOT_NULL(mapping);
        VERIFY_IS_NOT_NULL(scrollViewer);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The month view shows May 2021, far from the first day (March 1st 2021) of the range.
            leadingBefore = GetLeadingVisibleIndex(mapping, scrollViewer, itemCount);
            VERIFY_IS_TRUE(leadingBefore > IndexOfDate(2021, 4, 1));
            VERIFY_ARE_EQUAL(6, GetWeekLayout(mapping, panel).sameRowPairs);

            panel->SetValue(orientationProperty, xaml_controls::Orientation::Vertical);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Vertical orientation stacks consecutive days in columns.");
            VERIFY_ARE_EQUAL(xaml_controls::Orientation::Vertical, safe_cast<xaml_controls::Orientation>(panel->GetValue(orientationProperty)));
            auto layout = GetWeekLayout(mapping, panel);
            VERIFY_IS_TRUE(layout.sameColumnPairs > 0);
            VERIFY_ARE_EQUAL(0, layout.sameRowPairs);
            LOG_OUTPUT(L"The day that led the visible window is in the leading column after the orientation change.");
            const int leadingIndex = GetLeadingVisibleIndex(mapping, scrollViewer, itemCount);
            VERIFY_IS_TRUE(leadingIndex >= 0);
            auto previousLeader = safe_cast<xaml::FrameworkElement^>(mapping->ContainerFromIndex(leadingBefore));
            auto leader = safe_cast<xaml::FrameworkElement^>(mapping->ContainerFromIndex(leadingIndex));
            VERIFY_IS_NOT_NULL(previousLeader);
            VERIFY_IS_NOT_NULL(leader);
            const auto previousLeaderPosition = previousLeader->TransformToVisual(scrollViewer)->TransformPoint(::Windows::Foundation::Point(0, 0));
            const auto leaderPosition = leader->TransformToVisual(scrollViewer)->TransformPoint(::Windows::Foundation::Point(0, 0));
            LOG_OUTPUT(L"Previously leading day at (%.1f, %.1f), leading day at (%.1f, %.1f)", previousLeaderPosition.X, previousLeaderPosition.Y, leaderPosition.X, leaderPosition.Y);
            VERIFY_IS_TRUE(std::abs(previousLeaderPosition.X - leaderPosition.X) < 0.5);
            VERIFY_IS_TRUE(previousLeaderPosition.X >= 0 && previousLeaderPosition.X < previousLeader->ActualWidth);
            VERIFY_IS_TRUE(previousLeaderPosition.Y >= 0 && previousLeaderPosition.Y + previousLeader->ActualHeight <= scrollViewer->ViewportHeight + 0.5);
            VERIFY_IS_TRUE(scrollViewer->HorizontalOffset > 0);

            // Back to the template's scrolling, which cannot scroll horizontally.
            scrollViewer->ClearValue(xaml_controls::ScrollViewer::HorizontalScrollModeProperty);
            scrollViewer->ClearValue(xaml_controls::ScrollViewer::HorizontalScrollBarVisibilityProperty);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            panel->SetValue(orientationProperty, xaml_controls::Orientation::Horizontal);
        });
        TestServices::WindowHelper->WaitForIdle();

        int realizedWithoutCache = 0;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Horizontal orientation restores the rows.");
            auto layout = GetWeekLayout(mapping, panel);
            VERIFY_ARE_EQUAL(6, layout.sameRowPairs);
            VERIFY_ARE_EQUAL(0, layout.sameColumnPairs);

            LOG_OUTPUT(L"CacheLength before the change: %.2f", safe_cast<double>(panel->GetValue(cacheLengthProperty)));
            panel->SetValue(cacheLengthProperty, 0.0);
            panel->UpdateLayout();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0.0, safe_cast<double>(panel->GetValue(cacheLengthProperty)));
            realizedWithoutCache = CountRealizedContainers(mapping, itemCount);
            LOG_OUTPUT(L"CacheLength 0: %d realized day containers", realizedWithoutCache);
            panel->SetValue(cacheLengthProperty, 6.0);
            panel->UpdateLayout();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(6.0, safe_cast<double>(panel->GetValue(cacheLengthProperty)));
            const int realizedWithCache = CountRealizedContainers(mapping, itemCount);
            LOG_OUTPUT(L"CacheLength 6: %d realized day containers", realizedWithCache);
            VERIFY_IS_TRUE(realizedWithCache > realizedWithoutCache);
        });
    }

    void CalendarViewGenerationCoverageIntegrationTests::VerifyDayItemChangingArgsInterfaceIdentity()
    {
        TestCleanupWrapper cleanup;

        struct IdentityState
        {
            bool done = false;
            std::vector<GUID> iids;
            std::vector<HRESULT> iidResults;
            bool allSameIdentity = true;
            HRESULT publicInterfaceResult = E_FAIL;
            bool publicInterfaceSameIdentity = false;
            HRESULT unknownInterfaceResult = S_OK;
            std::wstring runtimeClassName;
            std::shared_ptr<Event> inspected = std::make_shared<Event>();
        };
        auto state = std::make_shared<IdentityState>();
        auto changingRegistration = CreateSafeEventRegistration(xaml_controls::CalendarView, CalendarViewDayItemChanging);

        RunOnUIThread([&]()
        {
            auto calendarView = CreatePinnedCalendarView();
            changingRegistration.Attach(calendarView, ref new DayItemChangingHandler(
                [state](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                if (state->done)
                {
                    return;
                }
                state->done = true;

                auto inspectable = reinterpret_cast<IInspectable*>(args);
                // No VERIFY in the handler: results are checked on the test thread.
                wrl::ComPtr<IUnknown> identity;
                if (FAILED(inspectable->QueryInterface(IID_PPV_ARGS(&identity))))
                {
                    state->allSameIdentity = false;
                }

                ULONG count = 0;
                IID* iids = nullptr;
                if (SUCCEEDED(inspectable->GetIids(&count, &iids)))
                {
                    state->iids.assign(iids, iids + count);
                    ::CoTaskMemFree(iids);
                }
                for (const auto& iid : state->iids)
                {
                    wrl::ComPtr<IUnknown> unknown;
                    const HRESULT hr = inspectable->QueryInterface(iid, reinterpret_cast<void**>(unknown.GetAddressOf()));
                    state->iidResults.push_back(hr);
                    wrl::ComPtr<IUnknown> unknownIdentity;
                    if (FAILED(hr) || FAILED(unknown.As(&unknownIdentity)) || unknownIdentity.Get() != identity.Get())
                    {
                        state->allSameIdentity = false;
                    }
                }

                wrl::ComPtr<IUnknown> publicInterface;
                state->publicInterfaceResult = inspectable->QueryInterface(c_iidICalendarViewDayItemChangingEventArgs, reinterpret_cast<void**>(publicInterface.GetAddressOf()));
                wrl::ComPtr<IUnknown> publicIdentity;
                state->publicInterfaceSameIdentity = SUCCEEDED(state->publicInterfaceResult) &&
                    SUCCEEDED(publicInterface.As(&publicIdentity)) && publicIdentity.Get() == identity.Get();

                // An interface the args do not implement.
                const GUID unknownIid = { 0x1d6c3e0a, 0x5b0f, 0x4a52, { 0x9c, 0x4e, 0x2b, 0x7a, 0x1f, 0x93, 0x60, 0xd4 } };
                wrl::ComPtr<IUnknown> notImplemented;
                state->unknownInterfaceResult = inspectable->QueryInterface(unknownIid, reinterpret_cast<void**>(notImplemented.GetAddressOf()));

                HSTRING className = nullptr;
                if (SUCCEEDED(inspectable->GetRuntimeClassName(&className)))
                {
                    state->runtimeClassName = ::WindowsGetStringRawBuffer(className, nullptr);
                    ::WindowsDeleteString(className);
                }
                state->inspected->Set();
            }));
            TestServices::WindowHelper->WindowContent = calendarView;
        });
        state->inspected->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Runtime class name: %s, %u interfaces reported", state->runtimeClassName.c_str(), static_cast<unsigned int>(state->iids.size()));
        VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Controls.CalendarViewDayItemChangingEventArgs"), state->runtimeClassName);
        VERIFY_IS_TRUE(std::find(state->iids.begin(), state->iids.end(), c_iidICalendarViewDayItemChangingEventArgs) != state->iids.end());
        for (const auto hr : state->iidResults)
        {
            VERIFY_SUCCEEDED(hr);
        }
        VERIFY_IS_TRUE(state->allSameIdentity);
        VERIFY_SUCCEEDED(state->publicInterfaceResult);
        VERIFY_IS_TRUE(state->publicInterfaceSameIdentity);
        VERIFY_ARE_EQUAL(E_NOINTERFACE, state->unknownInterfaceResult);

        RunOnUIThread([&]()
        {
            changingRegistration.Detach();
        });
    }

    void CalendarViewGenerationCoverageIntegrationTests::VerifyDayItemChangingArgsCallsEmitPublicApiCallEvents()
    {
        TestCleanupWrapper cleanup;

        // Loads a CalendarView, then (after beforeTrigger) brings another month into view; the target day item realized for
        // it makes the registration.
        const auto registerAfterLoad = [](RegistrationKind kind, const std::function<void()>& beforeTrigger)
        {
            auto state = std::make_shared<RegistrationState>();
            state->kind = kind;
            auto changingRegistration = CreateSafeEventRegistration(xaml_controls::CalendarView, CalendarViewDayItemChanging);
            xaml_controls::CalendarView^ calendarView = nullptr;
            RunOnUIThread([&]()
            {
                calendarView = CreatePinnedCalendarView();
                changingRegistration.Attach(calendarView, ref new DayItemChangingHandler(
                    [state](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
                {
                    // A container that is prepared again for another day loses its registration, so the target day
                    // registers each time it is prepared.
                    if (!state->armed || args->InRecycleQueue || !IsSameEnUsGregorianDay(args->Item->Date, state->triggerDate))
                    {
                        return;
                    }
                    ++state->registrations;
                    auto callback = ref new DayItemChangingHandler(
                        [state](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ callbackArgs)
                    {
                        state->callbackPhases.push_back(callbackArgs->Phase);
                        state->callbackEvent->Set();
                    });
                    try
                    {
                        switch (state->kind)
                        {
                        case RegistrationKind::Callback:
                            args->RegisterUpdateCallback(callback);
                            break;
                        case RegistrationKind::PhasedCallback:
                            args->RegisterUpdateCallback(c_requestedPhase, callback);
                            break;
                        case RegistrationKind::NullCallback:
                            args->RegisterUpdateCallback(static_cast<DayItemChangingHandler^>(nullptr));
                            break;
                        }
                    }
                    catch (Platform::Exception^ e)
                    {
                        state->registrationResult = e->HResult;
                    }
                }));
                TestServices::WindowHelper->WindowContent = calendarView;
            });
            TestServices::WindowHelper->WaitForIdle();

            beforeTrigger();
            RunOnUIThread([&]()
            {
                state->triggerDate = MakeEnUsGregorianDate(2022, 2, 10);
                state->armed = true;
                calendarView->SetDisplayDate(state->triggerDate);
            });
            const ULONGLONG deadline = ::GetTickCount64() + 10000;
            unsigned int registrations = 0;
            for (;;)
            {
                RunOnUIThread([&]()
                {
                    registrations = state->registrations;
                });
                if (registrations > 0 || ::GetTickCount64() > deadline)
                {
                    break;
                }
                ::Sleep(50);
            }
            TestServices::WindowHelper->WaitForIdle();
            LOG_OUTPUT(L"%u registrations made", registrations);
            VERIFY_IS_TRUE(registrations > 0);
            if (kind != RegistrationKind::NullCallback)
            {
                // The registered callback runs while the realized item goes through its later phases.
                state->callbackEvent->WaitForDefault();
            }
            return std::make_pair(state, std::move(changingRegistration));
        };
        // Runs a scenario with a fresh trace session that the scenario starts right before its trigger, and returns the
        // recorded PublicApiCall events. Other XAML activity writes PublicApiCall events too, so the calls are matched by
        // method name, start/stop, object and HR. A session that did not record the canary call made right after it
        // started, or that lost events, is not trusted; the scenario then runs again (at most three times) with a new session.
        const auto runTraced = [](const std::function<void(const std::function<void()>&)>& scenario)
        {
            for (int attempt = 1; attempt <= 3; ++attempt)
            {
                std::unique_ptr<PublicApiCallFileTrace> trace;
                scenario([&]()
                {
                    trace = std::make_unique<PublicApiCallFileTrace>();
                    if (trace->IsRunning())
                    {
                        WriteCanaryCall();
                    }
                });
                VERIFY_IS_NOT_NULL(trace.get());
                VERIFY_IS_TRUE(trace->IsRunning());
                auto records = trace->StopAndRead();
                const bool canaryRecorded = std::any_of(records.begin(), records.end(), [](const PublicApiCallRecord& record) { return record.methodName == c_canaryMethod; });
                if (canaryRecorded && trace->EventsLost() == 0)
                {
                    return records;
                }
                LOG_OUTPUT(L"Attempt %d: the trace session %s; running the scenario again.", attempt,
                    canaryRecorded ? L"lost events" : L"did not record the canary call");
            }
            VERIFY_FAIL(L"No trace session recorded the canary call without losing events.");
            return std::vector<PublicApiCallRecord>();
        };
        // Runs one registration scenario under a trace session; returns the scenario state and the recorded events.
        const auto runRegistration = [&](RegistrationKind kind)
        {
            std::shared_ptr<RegistrationState> state;
            auto records = runTraced([&](const std::function<void()>& startTrace)
            {
                auto loaded = registerAfterLoad(kind, startTrace);
                state = loaded.first;
                RunOnUIThread([&]()
                {
                    loaded.second.Detach();
                    TestServices::WindowHelper->WindowContent = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
            });
            VERIFY_IS_NOT_NULL(state.get());
            return std::make_pair(state, std::move(records));
        };

        // Positive control: a traced CalendarView call made directly by the test (CalendarView.SetDisplayDate) is recorded,
        // so a missing call below means the call under test was not traced.
        {
            auto records = runTraced([](const std::function<void()>& startTrace)
            {
                startTrace();
                RunOnUIThread([]()
                {
                    CreatePinnedCalendarView()->SetDisplayDate(MakeEnUsGregorianDate(2021, 6, 1));
                });
            });
            VERIFY_IS_TRUE(HasTracedCall(records, "CalendarView_SetDisplayDate", S_OK));
        }

        LOG_OUTPUT(L"RegisterUpdateCallback(callback) succeeds and writes a start event and a stop event with S_OK.");
        auto scenario = runRegistration(RegistrationKind::Callback);
        VERIFY_IS_TRUE(HasTracedCall(scenario.second, "CalendarViewDayItemChangingEventArgs_RegisterUpdateCallback", S_OK));
        VERIFY_ARE_EQUAL(S_OK, scenario.first->registrationResult);
        LOG_OUTPUT(L"Without a phase, the callback runs in the next phase (%u callbacks).", static_cast<unsigned int>(scenario.first->callbackPhases.size()));
        VERIFY_IS_TRUE(!scenario.first->callbackPhases.empty());
        VERIFY_ARE_EQUAL(1u, scenario.first->callbackPhases.front());
        LOG_OUTPUT(L"Realizing day items resets the args lifetime, which writes a start event and a stop event with S_OK.");
        VERIFY_IS_TRUE(HasTracedCall(scenario.second, "CalendarViewDayItemChangingEventArgs_ResetLifetime", S_OK));

        LOG_OUTPUT(L"RegisterUpdateCallback(phase, callback) writes a start event and a stop event with S_OK, and the callback runs in the requested phase.");
        scenario = runRegistration(RegistrationKind::PhasedCallback);
        VERIFY_IS_TRUE(HasTracedCall(scenario.second, "CalendarViewDayItemChangingEventArgs_RegisterUpdateCallbackWithPhase", S_OK));
        VERIFY_ARE_EQUAL(S_OK, scenario.first->registrationResult);
        VERIFY_IS_TRUE(!scenario.first->callbackPhases.empty());
        VERIFY_ARE_EQUAL(c_requestedPhase, scenario.first->callbackPhases.front());

        LOG_OUTPUT(L"RegisterUpdateCallback(null) fails with E_INVALIDARG, which its stop event reports after a start event.");
        scenario = runRegistration(RegistrationKind::NullCallback);
        VERIFY_IS_TRUE(HasTracedCall(scenario.second, "CalendarViewDayItemChangingEventArgs_RegisterUpdateCallback", E_INVALIDARG));
        VERIFY_ARE_EQUAL(E_INVALIDARG, scenario.first->registrationResult);
        VERIFY_IS_TRUE(scenario.first->callbackPhases.empty());
    }

} } } } } }
