// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include "PopupsAndMenusApiTelemetryIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>
#include <evntrace.h>
#include <evntcons.h>
#include <tdh.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "tdh.lib")

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    // A XamlTelemetry PublicApiCall event: a traced call writes a start event (HR 0) and a stop event with its result.
    struct ApiCall
    {
        std::string method;
        uint64_t object = 0;
        uint32_t hr = 0;
        bool isStart = false;
    };

    // Private in-process ETW session logging the XAML provider to a file read after it stops (no elevation, no dropped events).
    class ApiCallTrace
    {
    public:
        ApiCallTrace()
        {
            static LONG s_count = 0;
            const std::wstring name = L"MuxMenuApiCalls" + std::to_wstring(::GetCurrentProcessId()) + L"_" + std::to_wstring(::InterlockedIncrement(&s_count));
            wchar_t temp[MAX_PATH] = {};
            ::GetTempPathW(MAX_PATH, temp);
            m_file = temp + name + L".etl";
            const size_t nameBytes = (name.size() + 1) * sizeof(wchar_t);
            m_properties.assign(sizeof(EVENT_TRACE_PROPERTIES) + nameBytes + (m_file.size() + 1) * sizeof(wchar_t), 0);
            auto p = Properties();
            p->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
            p->Wnode.ClientContext = 1; // QueryPerformanceCounter time stamps
            p->Wnode.Guid = WINDOWS_UI_XAML_ETW_PROVIDER; // a private session is tied to its provider
            p->BufferSize = 1024; // KB
            p->MinimumBuffers = 8;
            p->MaximumBuffers = 64;
            p->LogFileMode = EVENT_TRACE_PRIVATE_LOGGER_MODE | EVENT_TRACE_PRIVATE_IN_PROC | EVENT_TRACE_FILE_MODE_SEQUENTIAL;
            p->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
            p->LogFileNameOffset = static_cast<ULONG>(sizeof(EVENT_TRACE_PROPERTIES) + nameBytes);
            wcscpy_s(reinterpret_cast<wchar_t*>(m_properties.data() + p->LogFileNameOffset), m_file.size() + 1, m_file.c_str());
            // Generated wrappers trace only while the ApiCall events are enabled; the timeout completes the enable first.
            m_running = ::StartTraceW(&m_session, name.c_str(), p) == ERROR_SUCCESS &&
                ::EnableTraceEx2(m_session, &WINDOWS_UI_XAML_ETW_PROVIDER, EVENT_CONTROL_CODE_ENABLE_PROVIDER, 0xFF,
                    ApiFunctionCallStart.Keyword | ApiFunctionCallStop.Keyword, 0, 5000, nullptr) == ERROR_SUCCESS;
        }

        ~ApiCallTrace()
        {
            Stop();
            ::DeleteFileW(m_file.c_str());
        }

        bool IsRunning() const { return m_running; }
        ULONG EventsLost() const { return m_eventsLost; }

        // Stops the session; returns its PublicApiCall events in time-stamp order.
        std::vector<ApiCall> StopAndRead()
        {
            Stop();
            std::vector<ApiCall> calls;
            EVENT_TRACE_LOGFILEW logFile{};
            logFile.LogFileName = const_cast<LPWSTR>(m_file.c_str());
            logFile.ProcessTraceMode = PROCESS_TRACE_MODE_EVENT_RECORD;
            logFile.EventRecordCallback = &ApiCallTrace::OnEvent;
            logFile.Context = &calls;
            TRACEHANDLE consumer = ::OpenTraceW(&logFile);
            if (consumer != INVALID_PROCESSTRACE_HANDLE)
            {
                ::ProcessTrace(&consumer, 1, nullptr, nullptr);
                ::CloseTrace(consumer);
            }
            LOG_OUTPUT(L"Read %u PublicApiCall events; %u events lost.", static_cast<unsigned int>(calls.size()), m_eventsLost);
            return calls;
        }

    private:
        EVENT_TRACE_PROPERTIES* Properties()
        {
            auto p = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(m_properties.data());
            p->Wnode.BufferSize = static_cast<ULONG>(m_properties.size());
            return p;
        }

        // A session that could not be stopped (so its file may not be flushed) counts as having lost events.
        void Stop()
        {
            m_running = false;
            if (m_session != 0)
            {
                m_eventsLost = ::ControlTraceW(m_session, nullptr, Properties(), EVENT_TRACE_CONTROL_STOP) == ERROR_SUCCESS ?
                    Properties()->EventsLost : ULONG_MAX;
            }
            m_session = 0;
        }

        static bool Read(PEVENT_RECORD record, const wchar_t* name, std::vector<BYTE>& value)
        {
            PROPERTY_DATA_DESCRIPTOR descriptor{ reinterpret_cast<ULONGLONG>(name), ULONG_MAX, 0 };
            ULONG size = 0;
            if (::TdhGetPropertySize(record, 0, nullptr, 1, &descriptor, &size) != ERROR_SUCCESS || size == 0)
            {
                return false;
            }
            value.assign(size, 0);
            return ::TdhGetProperty(record, 0, nullptr, 1, &descriptor, size, value.data()) == ERROR_SUCCESS;
        }

        // Runs inside ProcessTrace; must not throw.
        static void WINAPI OnEvent(PEVENT_RECORD record)
        {
            try
            {
                ULONG size = 0;
                if (!::IsEqualGUID(record->EventHeader.ProviderId, WINDOWS_UI_XAML_ETW_PROVIDER) ||
                    ::TdhGetEventInformation(record, 0, nullptr, nullptr, &size) != ERROR_INSUFFICIENT_BUFFER)
                {
                    return;
                }
                std::vector<BYTE> info(size), isStart, object, method, hr;
                auto eventInfo = reinterpret_cast<PTRACE_EVENT_INFO>(info.data());
                if (::TdhGetEventInformation(record, 0, nullptr, eventInfo, &size) != ERROR_SUCCESS || eventInfo->TaskNameOffset == 0 ||
                    wcscmp(reinterpret_cast<const wchar_t*>(info.data() + eventInfo->TaskNameOffset), L"PublicApiCall") != 0 ||
                    !Read(record, L"IsStart", isStart) || !Read(record, L"ObjectPointer", object) || !Read(record, L"MethodName", method) ||
                    !Read(record, L"HR", hr) || object.size() != sizeof(uint64_t) || hr.size() != sizeof(uint32_t))
                {
                    return;
                }
                ApiCall call;
                call.isStart = isStart[0] != 0;
                memcpy(&call.object, object.data(), sizeof(uint64_t));
                memcpy(&call.hr, hr.data(), sizeof(uint32_t));
                call.method.assign(reinterpret_cast<const char*>(method.data()), strnlen(reinterpret_cast<const char*>(method.data()), method.size()));
                static_cast<std::vector<ApiCall>*>(record->UserContext)->push_back(std::move(call));
            }
            catch (...)
            {
                // ETW callback thread: a record that cannot be decoded is skipped; the test asserts the expected calls afterwards.
            }
        }

        std::wstring m_file;
        std::vector<BYTE> m_properties;
        TRACEHANDLE m_session = 0;
        ULONG m_eventsLost = 0;
        bool m_running = false;
    };

    // Index just past the first call of `method` starting at or after `from` that returns `hr` (start event with HR 0, then
    // the stop event of the same object with that HR); 0 if there is none.
    size_t FindCall(const std::vector<ApiCall>& calls, size_t from, const std::string& method, HRESULT hr)
    {
        for (size_t start = from; start < calls.size(); ++start)
        {
            if (calls[start].isStart && calls[start].hr == 0 && calls[start].method == method)
            {
                for (size_t stop = start + 1; stop < calls.size(); ++stop)
                {
                    if (!calls[stop].isStart && calls[stop].object == calls[start].object && calls[stop].method == method)
                    {
                        if (calls[stop].hr == static_cast<uint32_t>(hr))
                        {
                            return stop + 1;
                        }
                        break;
                    }
                }
            }
        }
        return 0;
    }

    using CallStep = std::vector<std::pair<std::string, HRESULT>>;

    // Each step's calls must follow the previous step's; the order of the calls the product makes for one step is free.
    void VerifyCallSteps(const std::vector<ApiCall>& calls, size_t cursor, const std::vector<CallStep>& steps)
    {
        for (const auto& step : steps)
        {
            size_t stepEnd = cursor;
            for (const auto& call : step)
            {
                const size_t end = FindCall(calls, cursor, call.first, call.second);
                LOG_OUTPUT(L"%S returning 0x%08X: %s", call.first.c_str(), static_cast<uint32_t>(call.second), end != 0 ? L"found" : L"NOT FOUND");
                VERIFY_IS_TRUE(end != 0);
                stepEnd = (std::max)(stepEnd, end);
            }
            cursor = stepEnd;
        }
    }

    // Runs the scenario under a fresh session; returns the events and, in cursor, the index just past a canary call
    // (Control.ApplyTemplate, which the scenarios do not make) made when the session started. A session that missed the
    // canary or lost events is not trusted: the scenario then runs once more under a new session.
    std::vector<ApiCall> RunTraced(const std::function<void()>& scenario, size_t& cursor)
    {
        for (int attempt = 1; attempt <= 2; ++attempt)
        {
            ApiCallTrace trace;
            if (trace.IsRunning())
            {
                RunOnUIThread([]() { (ref new xaml_controls::Button())->ApplyTemplate(); });
                scenario();
                auto calls = trace.StopAndRead();
                cursor = FindCall(calls, 0, "Control_ApplyTemplate", S_OK);
                if (cursor != 0 && trace.EventsLost() == 0)
                {
                    return calls;
                }
            }
            LOG_OUTPUT(L"Attempt %d: the session did not start, missed the canary call or lost events.", attempt);
        }
        VERIFY_FAIL(L"No trace session recorded the scenario completely.");
        return std::vector<ApiCall>();
    }

    // Runs the action on the UI thread; returns the HRESULT of the WinRT exception it throws, or S_OK.
    HRESULT RunOnUIThreadForResult(const std::function<void()>& action)
    {
        HRESULT hr = S_OK;
        RunOnUIThread([&]()
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
        });
        return hr;
    }

    // Polls (bounded) until the owner's sub menu is open/closed; false if it never was.
    bool WaitForSubMenu(xaml_controls::ISubMenuOwner^ owner, bool open, ULONGLONG timeoutMs = 5000)
    {
        const ULONGLONG deadline = ::GetTickCount64() + timeoutMs;
        bool isOpen = !open;
        for (;;)
        {
            RunOnUIThread([&]() { isOpen = owner->IsSubMenuOpen; });
            if (isOpen == open || ::GetTickCount64() >= deadline)
            {
                return isOpen == open;
            }
            ::Sleep(50);
        }
    }

    // Expands the menu item through its automation peer and waits for its sub menu to open.
    bool ExpandSubMenu(xaml::UIElement^ item, xaml_controls::ISubMenuOwner^ owner)
    {
        VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]()
        {
            safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item)
                ->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse))->Expand();
        }));
        const bool opened = WaitForSubMenu(owner, true);
        TestServices::WindowHelper->WaitForIdle();
        return opened;
    }

    // Starts and cancels a delayed close, then waits for several close delays (400 ms by default).
    void DelayAndCancelClose(xaml_controls::ISubMenuOwner^ owner)
    {
        VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { owner->DelayCloseSubMenu(); owner->CancelCloseSubMenu(); }));
        ::Sleep(1500);
        TestServices::WindowHelper->WaitForIdle();
    }

    template <typename THandler>
    THandler^ SetOnRaised(const std::shared_ptr<Event>& event)
    {
        return ref new THandler([event](Platform::Object^, Platform::Object^) { event->Set(); });
    }

    struct MenuScene
    {
        xaml_controls::Button^ target;
        xaml_controls::MenuFlyout^ menu;
        xaml_controls::MenuFlyoutSubItem^ sub;
        xaml_controls::MenuFlyoutSubItem^ nested;
        xaml_controls::SplitMenuFlyoutItem^ split;
        xaml_controls::ISubMenuOwner^ subOwner;
        xaml_controls::ISubMenuOwner^ nestedOwner;
        xaml_controls::ISubMenuOwner^ splitOwner;
    };

    struct FlyoutScene
    {
        xaml_controls::StackPanel^ root;
        xaml_controls::Button^ owner;
        xaml_controls::Border^ target;
        xaml_controls::Flyout^ flyout;
        xaml_primitives::IFlyoutBasePrivate^ flyoutPrivate;
        xaml_controls::CommandBar^ bar;
        xaml_controls::IMenu^ barMenu;
        xaml_controls::ContentDialog^ dialog;
        xaml_controls::ContentDialogClosingDeferral^ deferral;
        wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ showOperation;
        int acceleratorInvocations = 0;
    };

    // Releases the scene's XAML objects on the UI thread; never throws (used from scope_exit).
    template <typename TScene>
    void ReleaseSceneNoThrow(std::shared_ptr<TScene>& scene)
    {
        try
        {
            RunOnUIThread([&]() { scene.reset(); TestServices::WindowHelper->WindowContent = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
        }
        catch (...)
        {
            LOG_OUTPUT(L"Cleanup: releasing the scene failed.");
        }
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    bool PopupsAndMenusApiTelemetryIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PopupsAndMenusApiTelemetryIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PopupsAndMenusApiTelemetryIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PopupsAndMenusApiTelemetryIntegrationTests::VerifySubMenuOwnerCallsEmitPublicApiTelemetry()
    {
        TestCleanupWrapper cleanup;

        HRESULT wrongThreadResult = S_OK;
        HRESULT splitWrongThreadResult = S_OK;
        size_t cursor = 0;
        const auto calls = RunTraced([&]()
        {
            auto s = std::make_shared<MenuScene>();
            auto release = wil::scope_exit([&]() { ReleaseSceneNoThrow(s); });
            auto opened = std::make_shared<Event>();
            auto closed = std::make_shared<Event>();
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                s->target = ref new xaml_controls::Button();
                root->Children->Append(s->target);
                s->menu = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                    L"<MenuFlyout xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"  <MenuFlyoutSubItem Text='Sub'>"
                    L"    <MenuFlyoutSubItem Text='Nested'><MenuFlyoutItem Text='Leaf'/></MenuFlyoutSubItem>"
                    L"    <MenuFlyoutItem Text='Sub child'/>"
                    L"  </MenuFlyoutSubItem>"
                    L"  <SplitMenuFlyoutItem Text='Split'><MenuFlyoutItem Text='Split child'/></SplitMenuFlyoutItem>"
                    L"</MenuFlyout>"));
                s->sub = safe_cast<xaml_controls::MenuFlyoutSubItem^>(s->menu->Items->GetAt(0));
                s->nested = safe_cast<xaml_controls::MenuFlyoutSubItem^>(s->sub->Items->GetAt(0));
                s->split = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(s->menu->Items->GetAt(1));
                s->subOwner = dynamic_cast<xaml_controls::ISubMenuOwner^>(s->sub);
                s->nestedOwner = dynamic_cast<xaml_controls::ISubMenuOwner^>(s->nested);
                s->splitOwner = dynamic_cast<xaml_controls::ISubMenuOwner^>(s->split);
                s->menu->Opened += SetOnRaised<wf::EventHandler<Platform::Object^>>(opened);
                s->menu->Closed += SetOnRaised<wf::EventHandler<Platform::Object^>>(closed);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(s->subOwner != nullptr && s->nestedOwner != nullptr && s->splitOwner != nullptr);
            if (s->subOwner == nullptr || s->nestedOwner == nullptr || s->splitOwner == nullptr)
            {
                return;
            }
            // Keep the mouse off the menu so that no hover opens or closes a sub menu.
            TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
            RunOnUIThread([&]() { s->menu->ShowAt(s->target); });
            opened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Expanding the sub item and its nested item opens both sub menus; a cancelled delayed close keeps them open.");
            VERIFY_IS_TRUE(ExpandSubMenu(s->sub, s->subOwner));
            VERIFY_IS_TRUE(ExpandSubMenu(s->nested, s->nestedOwner));
            DelayAndCancelClose(s->subOwner);
            VERIFY_IS_TRUE(WaitForSubMenu(s->subOwner, true, 0));
            VERIFY_IS_TRUE(WaitForSubMenu(s->nestedOwner, true, 0));

            LOG_OUTPUT(L"CloseSubMenuTree closes the item's sub menu and the nested one.");
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { s->subOwner->CloseSubMenuTree(); }));
            VERIFY_IS_TRUE(WaitForSubMenu(s->nestedOwner, false));
            VERIFY_IS_TRUE(WaitForSubMenu(s->subOwner, false));

            LOG_OUTPUT(L"Split item: a cancelled delayed close keeps the sub menu open; a delayed close and CloseSubMenuTree close it.");
            VERIFY_IS_TRUE(ExpandSubMenu(s->split, s->splitOwner));
            DelayAndCancelClose(s->splitOwner);
            VERIFY_IS_TRUE(WaitForSubMenu(s->splitOwner, true, 0));
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { s->splitOwner->DelayCloseSubMenu(); }));
            VERIFY_IS_TRUE(WaitForSubMenu(s->splitOwner, false));
            VERIFY_IS_TRUE(ExpandSubMenu(s->split, s->splitOwner));
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { s->splitOwner->CloseSubMenuTree(); }));
            VERIFY_IS_TRUE(WaitForSubMenu(s->splitOwner, false));

            LOG_OUTPUT(L"A sub menu owner call from a thread other than the UI thread fails.");
            {
                DisableErrorReportingScopeGuard errorReportingGuard;
                try
                {
                    s->subOwner->CloseSubMenuTree();
                    wrongThreadResult = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    wrongThreadResult = e->HResult;
                }
            }
            LOG_OUTPUT(L"Result: 0x%08X", static_cast<uint32_t>(wrongThreadResult));
            VERIFY_IS_TRUE(FAILED(wrongThreadResult));

            LOG_OUTPUT(L"A split item sub menu owner call from a thread other than the UI thread fails.");
            {
                DisableErrorReportingScopeGuard errorReportingGuard;
                try
                {
                    s->splitOwner->CloseSubMenuTree();
                    splitWrongThreadResult = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    splitWrongThreadResult = e->HResult;
                }
            }
            LOG_OUTPUT(L"Result: 0x%08X", static_cast<uint32_t>(splitWrongThreadResult));
            VERIFY_IS_TRUE(FAILED(splitWrongThreadResult));

            RunOnUIThread([&]() { s->menu->Hide(); });
            closed->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }, cursor);

        // Besides the calls the test makes itself, the expected steps deliberately include the internal calls that the
        // product routes through the generated, traced ISubMenuOwner/presenter wrappers (PrepareSubMenu, ClosePeerSubMenus,
        // PositionSubMenu, SetSubMenuDirection, RaiseAutomationPeerExpandCollapse, CloseSubMenu): those wrappers' PublicApiCall
        // lines in MenuFlyoutSubItem.g.cpp / SplitMenuFlyoutItem.g.cpp / MenuFlyoutPresenter.g.cpp are coverage targets of this
        // test. A refactor that calls the *Impl methods directly would legitimately need these expectations updated.
        const auto open = [](const std::string& owner) -> CallStep
        {
            return { { owner + "_PrepareSubMenu", S_OK }, { owner + "_ClosePeerSubMenus", S_OK }, { owner + "_OpenSubMenu", S_OK },
                { owner + "_PositionSubMenu", S_OK }, { owner + "_SetSubMenuDirection", S_OK }, { owner + "_RaiseAutomationPeerExpandCollapse", S_OK } };
        };
        VerifyCallSteps(calls, cursor, {
            open("MenuFlyoutSubItem"),
            { { "MenuFlyoutSubItem_OpenSubMenu", S_OK } },
            { { "MenuFlyoutSubItem_DelayCloseSubMenu", S_OK } },
            { { "MenuFlyoutSubItem_CancelCloseSubMenu", S_OK } },
            { { "MenuFlyoutSubItem_CloseSubMenuTree", S_OK }, { "MenuFlyoutPresenter_CloseSubMenu", S_OK }, { "MenuFlyoutSubItem_CloseSubMenu", S_OK } },
            open("SplitMenuFlyoutItem"),
            { { "SplitMenuFlyoutItem_DelayCloseSubMenu", S_OK } },
            { { "SplitMenuFlyoutItem_CancelCloseSubMenu", S_OK } },
            { { "SplitMenuFlyoutItem_DelayCloseSubMenu", S_OK } },
            { { "SplitMenuFlyoutItem_CloseSubMenu", S_OK }, { "SplitMenuFlyoutItem_RaiseAutomationPeerExpandCollapse", S_OK } },
            { { "SplitMenuFlyoutItem_OpenSubMenu", S_OK } },
            { { "SplitMenuFlyoutItem_CloseSubMenuTree", S_OK }, { "SplitMenuFlyoutItem_CloseSubMenu", S_OK } },
            { { "MenuFlyoutSubItem_CloseSubMenuTree", wrongThreadResult } },
            { { "SplitMenuFlyoutItem_CloseSubMenuTree", splitWrongThreadResult } },
        });
    }

    void PopupsAndMenusApiTelemetryIntegrationTests::VerifyFlyoutCommandBarAndDeferralCallsEmitPublicApiTelemetry()
    {
        TestCleanupWrapper cleanup;

        HRESULT noAttachedFlyoutResult = S_OK;
        size_t cursor = 0;
        const auto calls = RunTraced([&]()
        {
            auto s = std::make_shared<FlyoutScene>();
            auto release = wil::scope_exit([&]() { ReleaseSceneNoThrow(s); });
            auto flyoutOpened = std::make_shared<Event>();
            auto flyoutClosed = std::make_shared<Event>();
            auto barClosed = std::make_shared<Event>();
            auto dialogOpened = std::make_shared<Event>();
            auto dialogClosing = std::make_shared<Event>();
            auto dialogClosed = std::make_shared<Event>();
            std::weak_ptr<FlyoutScene> weakScene = s;
            RunOnUIThread([&]()
            {
                s->root = ref new xaml_controls::StackPanel();
                s->owner = ref new xaml_controls::Button();
                auto inner = ref new xaml_controls::Button();
                auto accelerator = ref new xaml_input::KeyboardAccelerator();
                accelerator->Key = ::Windows::System::VirtualKey::Number2;
                accelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
                accelerator->Invoked += ref new wf::TypedEventHandler<xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^>(
                    [weakScene](xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^ args)
                {
                    if (auto scene = weakScene.lock())
                    {
                        ++scene->acceleratorInvocations;
                    }
                    args->Handled = true;
                });
                inner->KeyboardAccelerators->Append(accelerator);
                auto ownerFlyout = ref new xaml_controls::Flyout();
                ownerFlyout->Content = inner;
                s->owner->Flyout = ownerFlyout;
                s->target = ref new xaml_controls::Border();
                s->target->Height = 40;
                s->flyout = ref new xaml_controls::Flyout();
                s->flyout->Content = ref new xaml_controls::TextBlock();
                s->flyout->Opened += SetOnRaised<wf::EventHandler<Platform::Object^>>(flyoutOpened);
                s->flyout->Closed += SetOnRaised<wf::EventHandler<Platform::Object^>>(flyoutClosed);
                s->flyoutPrivate = dynamic_cast<xaml_primitives::IFlyoutBasePrivate^>(s->flyout);
                s->bar = ref new xaml_controls::CommandBar();
                s->bar->SecondaryCommands->Append(ref new xaml_controls::AppBarButton());
                s->bar->Closed += SetOnRaised<wf::EventHandler<Platform::Object^>>(barClosed);
                s->barMenu = dynamic_cast<xaml_controls::IMenu^>(s->bar);
                s->root->Children->Append(s->owner);
                s->root->Children->Append(s->target);
                s->root->Children->Append(s->bar);
                TestServices::WindowHelper->WindowContent = s->root;
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(s->flyoutPrivate != nullptr && s->barMenu != nullptr);
            if (s->flyoutPrivate == nullptr || s->barMenu == nullptr)
            {
                return;
            }
            // Runs the action on the UI thread, waits for the flyout event and checks the flyout's IsOpen.
            const auto flyoutAction = [&](const std::function<void()>& action, const std::shared_ptr<Event>& flyoutEvent, bool expectOpen)
            {
                flyoutEvent->Reset();
                VERIFY_SUCCEEDED(RunOnUIThreadForResult(action));
                flyoutEvent->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();
                bool isOpen = !expectOpen;
                RunOnUIThread([&]() { isOpen = s->flyout->IsOpen; });
                VERIFY_ARE_EQUAL(expectOpen, isOpen);
            };
            const auto hide = [&]() { s->flyout->Hide(); };

            LOG_OUTPUT(L"ShowAt opens the flyout; date/time picker placement keeps it open; Hide closes it.");
            flyoutAction([&]() { s->flyout->ShowAt(s->target); }, flyoutOpened, true);
            bool isOpen = false;
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { s->flyoutPrivate->PlaceFlyoutForDateTimePicker(wf::Point(30, 20)); }));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { isOpen = s->flyout->IsOpen; });
            VERIFY_IS_TRUE(isOpen);
            flyoutAction(hide, flyoutClosed, false);

            LOG_OUTPUT(L"ShowAt with options and ShowAttachedFlyout open the flyout.");
            flyoutAction([&]()
            {
                auto options = ref new xaml_primitives::FlyoutShowOptions();
                options->Position = ref new Platform::Box<wf::Point>(wf::Point(10, 5));
                s->flyout->ShowAt(s->target, options);
            }, flyoutOpened, true);
            flyoutAction(hide, flyoutClosed, false);
            flyoutAction([&]()
            {
                xaml_primitives::FlyoutBase::SetAttachedFlyout(s->target, s->flyout);
                xaml_primitives::FlyoutBase::ShowAttachedFlyout(s->target);
            }, flyoutOpened, true);
            bool targetMatches = false;
            RunOnUIThread([&]() { targetMatches = ControlHelper::AreSameObject(s->flyout->Target, s->target); });
            VERIFY_IS_TRUE(targetMatches);
            flyoutAction(hide, flyoutClosed, false);

            LOG_OUTPUT(L"ShowAttachedFlyout on an element without an attached flyout fails and opens nothing.");
            {
                DisableErrorReportingScopeGuard errorReportingGuard;
                noAttachedFlyoutResult = RunOnUIThreadForResult([&]() { xaml_primitives::FlyoutBase::ShowAttachedFlyout(s->root); });
            }
            LOG_OUTPUT(L"Result: 0x%08X", static_cast<uint32_t>(noAttachedFlyoutResult));
            VERIFY_IS_TRUE(FAILED(noAttachedFlyoutResult));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { isOpen = s->flyout->IsOpen || s->owner->Flyout->IsOpen; });
            VERIFY_IS_FALSE(isOpen);

            LOG_OUTPUT(L"Ctrl+2 on the focused Button invokes the accelerator in its closed Flyout without opening it.");
            FocusTestHelper::EnsureFocus(s->owner, xaml::FocusState::Keyboard, 3);
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan#$d$_2#$u$_2#$u$_ctrlscan");
            TestServices::WindowHelper->WaitForIdle();
            int invocations = 0;
            RunOnUIThread([&]()
            {
                invocations = s->acceleratorInvocations;
                isOpen = s->owner->Flyout->IsOpen;
            });
            VERIFY_ARE_EQUAL(1, invocations);
            VERIFY_IS_FALSE(isOpen);

            LOG_OUTPUT(L"IMenu.Close closes the open CommandBar; without a page bottom app bar there is no current bottom CommandBar.");
            RunOnUIThread([&]() { s->bar->IsOpen = true; });
            TestServices::WindowHelper->WaitForIdle();
            bool wasOpen = false;
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { wasOpen = s->bar->IsOpen; s->barMenu->Close(); }));
            VERIFY_IS_TRUE(wasOpen);
            barClosed->WaitForDefault();
            bool bottomBarIsNull = false;
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]()
            {
                isOpen = s->bar->IsOpen;
                Platform::Object^ factory = nullptr;
                if (SUCCEEDED(::Windows::Foundation::GetActivationFactory(
                    Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.CommandBar").Get(), reinterpret_cast<IInspectable**>(&factory))))
                {
                    auto statics = dynamic_cast<xaml_controls::ICommandBarStaticsPrivate^>(factory);
                    bottomBarIsNull = statics != nullptr && statics->GetCurrentBottomCommandBar(s->root->XamlRoot) == nullptr;
                }
            }));
            VERIFY_IS_FALSE(isOpen);
            VERIFY_IS_TRUE(bottomBarIsNull);

            LOG_OUTPUT(L"A ContentDialog whose Closing handler took a deferral closes once the deferral completes.");
            RunOnUIThread([&]()
            {
                s->dialog = ref new xaml_controls::ContentDialog();
                s->dialog->CloseButtonText = L"Close";
                s->dialog->XamlRoot = s->root->XamlRoot;
                s->dialog->Opened += SetOnRaised<wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^>>(dialogOpened);
                s->dialog->Closed += SetOnRaised<wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^>>(dialogClosed);
                s->dialog->Closing += ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^>(
                    [weakScene, dialogClosing](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^ args)
                {
                    if (auto scene = weakScene.lock())
                    {
                        scene->deferral = args->GetDeferral();
                    }
                    dialogClosing->Set();
                });
                s->showOperation = s->dialog->ShowAsync();
            });
            dialogOpened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { s->dialog->Hide(); });
            dialogClosing->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_FALSE(dialogClosed->HasFired());
            VERIFY_SUCCEEDED(RunOnUIThreadForResult([&]() { s->deferral->Complete(); }));
            dialogClosed->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }, cursor);

        // FlyoutBase_CreatePresenter and FlyoutBase_OnProcessKeyboardAccelerators are internal calls the product makes through
        // the generated, traced FlyoutBase wrappers; they are expected deliberately because those wrappers' PublicApiCall lines
        // in FlyoutBase.g.cpp are coverage targets of this test.
        VerifyCallSteps(calls, cursor, {
            { { "FlyoutBase_ShowAt", S_OK }, { "FlyoutBase_CreatePresenter", S_OK } },
            { { "FlyoutBase_PlaceFlyoutForDateTimePicker", S_OK } },
            { { "FlyoutBase_Hide", S_OK } },
            { { "FlyoutBase_ShowAtWithOptions", S_OK } },
            { { "FlyoutBase_Hide", S_OK } },
            { { "FlyoutBase_ShowAttachedFlyout", S_OK } },
            { { "FlyoutBase_Hide", S_OK } },
            { { "FlyoutBase_ShowAttachedFlyout", noAttachedFlyoutResult } },
            { { "FlyoutBase_TryInvokeKeyboardAccelerator", S_OK }, { "FlyoutBase_OnProcessKeyboardAccelerators", S_OK } },
            { { "CommandBar_Close", S_OK } },
            { { "CommandBar_GetCurrentBottomCommandBar", S_OK } },
            { { "ContentDialogClosingDeferral_Complete", S_OK } },
        });
    }

} } } } } }
