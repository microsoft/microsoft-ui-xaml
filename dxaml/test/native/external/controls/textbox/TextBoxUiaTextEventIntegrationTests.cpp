// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxUiaTextEventIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <AutomationClient\AutomationGenericTests.h>

#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;
using namespace std::chrono_literals;

namespace {

    // AutomationId of every sender of one UIA event (cached with the event, so the handler never calls the provider).
    struct EventRecords
    {
        std::mutex lock;
        std::vector<std::wstring> senders;
    };

    class EventRecorder : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IUIAutomationEventHandler, wrl::FtmBase>
    {
    public:
        EventRecorder(EVENTID expectedEventId, std::shared_ptr<EventRecords> records) : m_expectedEventId(expectedEventId), m_records(std::move(records)) {}

        IFACEMETHODIMP HandleAutomationEvent(_In_ IUIAutomationElement* sender, EVENTID eventId) override
        {
            std::wstring id = (eventId == m_expectedEventId) ? L"<no id>" : L"<other event>";
            wil::unique_bstr automationId;
            if (eventId == m_expectedEventId && sender && SUCCEEDED(sender->get_CachedAutomationId(&automationId)) && automationId)
            {
                id = automationId.get();
            }
            std::lock_guard<std::mutex> guard(m_records->lock);
            m_records->senders.push_back(id);
            return S_OK;
        }

    private:
        EVENTID m_expectedEventId;
        std::shared_ptr<EventRecords> m_records;
    };

    std::vector<std::wstring> CopySenders(const std::shared_ptr<EventRecords>& records)
    {
        std::lock_guard<std::mutex> guard(records->lock);
        return records->senders;
    }

    int CountFrom(const std::shared_ptr<EventRecords>& records, const wchar_t* sender)
    {
        int count = 0;
        for (const auto& id : CopySenders(records))
        {
            if (id == sender)
            {
                ++count;
            }
        }
        return count;
    }

    bool WaitUntil(const std::function<bool()>& condition, std::chrono::milliseconds timeout = 10s)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!condition())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            ::Sleep(20);
        }
        return true;
    }

    xaml_controls::TextBox^ CreateTextBox(Platform::String^ automationId, Platform::String^ text)
    {
        auto textBox = ref new xaml_controls::TextBox();
        textBox->Width = 300;
        textBox->Text = text;
        xaml_automation::AutomationProperties::SetAutomationId(textBox, automationId);
        return textBox;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    bool TextBoxUiaTextEventIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxUiaTextEventIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxUiaTextEventIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxUiaTextEventIntegrationTests::VerifyTextAndSelectionChangesRaiseUiaTextPatternEvents()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ edited = nullptr;
        xaml_controls::TextBox^ selected = nullptr;
        auto releaseTextBoxes = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    edited = nullptr;
                    selected = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the TextBoxes on the UI thread failed.");
            }
        });

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            edited = CreateTextBox(L"edited", L"abc");
            selected = CreateTextBox(L"selected", L"hello");
            panel->Children->Append(edited);
            panel->Children->Append(selected);
            loadedRegistration.Attach(selected, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = panel;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto textChanged = std::make_shared<EventRecords>();
        auto selectionChanged = std::make_shared<EventRecords>();
        wrl::ComPtr<EventRecorder> textChangedRecorder = wrl::Make<EventRecorder>(UIA_Text_TextChangedEventId, textChanged);
        wrl::ComPtr<EventRecorder> selectionChangedRecorder = wrl::Make<EventRecorder>(UIA_Text_TextSelectionChangedEventId, selectionChanged);
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<IUIAutomationElement> windowElement;
        bool textChangedRegistered = false;
        bool selectionChangedRegistered = false;

        // The handlers are removed on every exit path; this guard never throws.
        auto removeHandlers = wil::scope_exit([&]()
        {
            if (automation && windowElement && (textChangedRegistered || selectionChangedRegistered))
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                    {
                        if (textChangedRegistered)
                        {
                            const HRESULT hr = automation->RemoveAutomationEventHandler(UIA_Text_TextChangedEventId, windowElement.Get(), textChangedRecorder.Get());
                            LOG_OUTPUT(L"Removing the TextChanged handler: 0x%08x", hr);
                        }
                        if (selectionChangedRegistered)
                        {
                            const HRESULT hr = automation->RemoveAutomationEventHandler(UIA_Text_TextSelectionChangedEventId, windowElement.Get(), selectionChangedRecorder.Get());
                            LOG_OUTPUT(L"Removing the TextSelectionChanged handler: 0x%08x", hr);
                        }
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Removing the UIA event handlers failed.");
                }
                textChangedRegistered = false;
                selectionChangedRegistered = false;
            }
        });

        // Listen on the window root (subtree scope) with the AutomationId cached, so the handlers never call back into a provider.
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
            manager->GetAutomation(&automation);
            manager->GetCurrentUIAutomationElement(&windowElement);
            if (!automation || !windowElement)
            {
                return;
            }
            wrl::ComPtr<IUIAutomationCacheRequest> cacheRequest;
            if (FAILED(automation->CreateCacheRequest(&cacheRequest)) || FAILED(cacheRequest->AddProperty(UIA_AutomationIdPropertyId)))
            {
                return;
            }
            textChangedRegistered = SUCCEEDED(automation->AddAutomationEventHandler(
                UIA_Text_TextChangedEventId, windowElement.Get(), TreeScope_Subtree, cacheRequest.Get(), textChangedRecorder.Get()));
            selectionChangedRegistered = SUCCEEDED(automation->AddAutomationEventHandler(
                UIA_Text_TextSelectionChangedEventId, windowElement.Get(), TreeScope_Subtree, cacheRequest.Get(), selectionChangedRecorder.Get()));
        });
        VERIFY_IS_NOT_NULL(automation.Get());
        VERIFY_IS_NOT_NULL(windowElement.Get());
        VERIFY_IS_TRUE(textChangedRegistered);
        VERIFY_IS_TRUE(selectionChangedRegistered);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"TextBox.Select raises TextSelectionChanged from the selected TextBox.");
        RunOnUIThread([&]() { selected->Select(1, 3); });
        VERIFY_IS_TRUE(WaitUntil([selectionChanged]() { return CountFrom(selectionChanged, L"selected") > 0; }));

        LOG_OUTPUT(L"Setting Text raises TextChanged from the edited TextBox.");
        RunOnUIThread([&]() { edited->Text = L"abcd"; });
        VERIFY_IS_TRUE(WaitUntil([textChanged]() { return CountFrom(textChanged, L"edited") > 0; }));

        // Fence: UIA delivers the events of this process in order, so once a TextSelectionChanged raised after the
        // Text change has arrived, any event raised by the Text change has arrived too.
        LOG_OUTPUT(L"A second Select on the selected TextBox raises another TextSelectionChanged.");
        TestServices::WindowHelper->WaitForIdle();
        const int selectionEventsBeforeFence = CountFrom(selectionChanged, L"selected");
        RunOnUIThread([&]() { selected->Select(0, 2); });
        VERIFY_IS_TRUE(WaitUntil([selectionChanged, selectionEventsBeforeFence]() { return CountFrom(selectionChanged, L"selected") > selectionEventsBeforeFence; }));

        // Each event id comes only from the TextBox whose change matches it (in-proc UIA may deliver duplicates).
        for (const auto& sender : CopySenders(textChanged))
        {
            LOG_OUTPUT(L"TextChanged from '%s'", sender.c_str());
            VERIFY_ARE_EQUAL(std::wstring(L"edited"), sender);
        }
        for (const auto& sender : CopySenders(selectionChanged))
        {
            LOG_OUTPUT(L"TextSelectionChanged from '%s'", sender.c_str());
            VERIFY_ARE_EQUAL(std::wstring(L"selected"), sender);
        }
    }
} } } } } }
