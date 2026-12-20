// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <collection.h>
#include <UIAWindowEventMappingIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>
#include <thread>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

namespace
{
    using AutomationEvents = xaml_automation_peers::AutomationEvents;

    struct EventMapping
    {
        AutomationEvents xamlEvent;
        EVENTID uiaEvent;
        const wchar_t* name;
    };

    // The XAML automation events this test subscribes to, with the UIA event each one must be reported as.
    const EventMapping c_eventMappings[] =
    {
        { AutomationEvents::ToolTipClosed, UIA_ToolTipClosedEventId, L"ToolTipClosed" },
        { AutomationEvents::MenuOpened, UIA_MenuOpenedEventId, L"MenuOpened" },
        { AutomationEvents::MenuClosed, UIA_MenuClosedEventId, L"MenuClosed" },
        { AutomationEvents::AsyncContentLoaded, UIA_AsyncContentLoadedEventId, L"AsyncContentLoaded" },
        { AutomationEvents::TextPatternOnTextChanged, UIA_Text_TextChangedEventId, L"TextPatternOnTextChanged" },
        { AutomationEvents::TextPatternOnTextSelectionChanged, UIA_Text_TextSelectionChangedEventId, L"TextPatternOnTextSelectionChanged" },
        { AutomationEvents::DragStart, UIA_Drag_DragStartEventId, L"DragStart" },
        { AutomationEvents::DragCancel, UIA_Drag_DragCancelEventId, L"DragCancel" },
        { AutomationEvents::DragComplete, UIA_Drag_DragCompleteEventId, L"DragComplete" },
        { AutomationEvents::DragEnter, UIA_DropTarget_DragEnterEventId, L"DragEnter" },
        { AutomationEvents::DragLeave, UIA_DropTarget_DragLeaveEventId, L"DragLeave" },
        { AutomationEvents::Dropped, UIA_DropTarget_DroppedEventId, L"Dropped" },
        { AutomationEvents::LiveRegionChanged, UIA_LiveRegionChangedEventId, L"LiveRegionChanged" },
        { AutomationEvents::ConversionTargetChanged, UIA_TextEdit_ConversionTargetChangedEventId, L"ConversionTargetChanged" },
        { AutomationEvents::TextEditTextChanged, UIA_TextEdit_TextChangedEventId, L"TextEditTextChanged" },
    };

    const std::chrono::milliseconds c_eventTimeout(10000);
    const std::chrono::milliseconds c_listenerTimeout(5000);

    // UIA notifies providers about added and removed subscriptions asynchronously to the client call, so wait (bounded)
    // until AutomationPeer::ListenerExists reports the expected state for every listed event.
    bool WaitForListenerState(bool expected, std::vector<std::wstring>& mismatches)
    {
        const auto deadline = std::chrono::steady_clock::now() + c_listenerTimeout;
        for (;;)
        {
            mismatches.clear();
            RunOnUIThread([&]()
            {
                for (const auto& mapping : c_eventMappings)
                {
                    if (xaml_automation_peers::AutomationPeer::ListenerExists(mapping.xamlEvent) != expected)
                    {
                        mismatches.push_back(mapping.name);
                    }
                }
            });
            if (mismatches.empty() || std::chrono::steady_clock::now() > deadline)
            {
                return mismatches.empty();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    bool UIAWindowEventMappingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool UIAWindowEventMappingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool UIAWindowEventMappingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void UIAWindowEventMappingIntegrationTests::VerifyAutomationEventsReachSubscribedUiaClients()
    {
        TestCleanupWrapper cleanup;
        std::vector<xaml_controls::Button^> senders;
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<IUIAutomationElement> host;
        auto handler = RecordingUiaEventHandler::Create();

        auto releaseObjects = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                host = nullptr;
                automation = nullptr;
            });
            RunOnUIThread([&]()
            {
                senders.clear();
            });
        });

        // Each mapping is raised from its own Button (AutomationId = the mapping's name), so every delivered event is tied
        // to the XAML event that was raised. The last Button raises events only after the client unsubscribed, so late
        // copies of the earlier deliveries cannot be mistaken for events delivered after unsubscribing.
        const size_t mappingCount = ARRAYSIZE(c_eventMappings);
        const wchar_t* const afterUnsubscribeId = L"AfterUnsubscribe";
        RunOnUIThread([&]()
        {
            std::vector<std::wstring> ids;
            for (const auto& mapping : c_eventMappings)
            {
                ids.push_back(mapping.name);
            }
            ids.push_back(afterUnsubscribeId);
            senders = CreateSenderButtons(ids);
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<std::wstring> mismatches;
        LOG_OUTPUT(L"Precondition: no client listens to any of the events yet.");
        VERIFY_IS_TRUE(WaitForListenerState(false, mismatches));
        if (!mismatches.empty())
        {
            return;
        }

        LOG_OUTPUT(L"Subscribe to every event on the host element with TreeScope_Subtree, which includes all sender Buttons.");
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            host = GetHostElement(automation.Get());
            if (!host)
            {
                return;
            }
            auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
            for (const auto& mapping : c_eventMappings)
            {
                VERIFY_SUCCEEDED(automation->AddAutomationEventHandler(mapping.uiaEvent, host.Get(), TreeScope_Subtree, cacheRequest.Get(), handler.Get()));
            }
        });
        if (!host)
        {
            return;
        }

        LOG_OUTPUT(L"After subscribing, ListenerExists reports every subscribed event.");
        const bool allListening = WaitForListenerState(true, mismatches);
        for (const auto& name : mismatches)
        {
            LOG_OUTPUT(L"ListenerExists is still false for %s.", name.c_str());
        }
        VERIFY_IS_TRUE(allListening);

        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < mappingCount; ++i)
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(senders[i]);
                VERIFY_IS_NOT_NULL(peer);
                if (peer)
                {
                    peer->RaiseAutomationEvent(c_eventMappings[i].xamlEvent);
                }
            }
        });

        const bool allReceived = handler->WaitFor([](const std::vector<UiaEventRecord>& records)
        {
            for (const auto& mapping : c_eventMappings)
            {
                if (!HasEvent(records, UiaEventKind::Automation, mapping.uiaEvent, mapping.name))
                {
                    return false;
                }
            }
            return true;
        }, c_eventTimeout);

        const auto records = handler->Snapshot();
        for (const auto& mapping : c_eventMappings)
        {
            const auto fromSender = RecordsFromSender(records, mapping.name);
            LOG_OUTPUT(L"%s: %u event(s) from its sender, expected UIA event %d.", mapping.name, static_cast<unsigned int>(fromSender.size()), static_cast<int>(mapping.uiaEvent));
            // The test host may deliver one in-proc UIA event more than once, so at least one delivery is required, and
            // every delivery from this sender must carry the UIA id of the one XAML event it raised.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<unsigned int>(fromSender.size()), 1u);
            for (const auto& record : fromSender)
            {
                if (record.kind != UiaEventKind::Automation || record.eventId != mapping.uiaEvent)
                {
                    LOG_OUTPUT(L"%s was reported as UIA event %d.", mapping.name, static_cast<int>(record.eventId));
                }
                VERIFY_ARE_EQUAL(static_cast<int>(UiaEventKind::Automation), static_cast<int>(record.kind));
                VERIFY_ARE_EQUAL(static_cast<int>(mapping.uiaEvent), static_cast<int>(record.eventId));
            }
        }
        VERIFY_IS_TRUE(allReceived);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            for (const auto& mapping : c_eventMappings)
            {
                VERIFY_SUCCEEDED(automation->RemoveAutomationEventHandler(mapping.uiaEvent, host.Get(), handler.Get()));
            }
        });

        LOG_OUTPUT(L"After unsubscribing, ListenerExists no longer reports any of the events.");
        const bool noneListening = WaitForListenerState(false, mismatches);
        for (const auto& name : mismatches)
        {
            LOG_OUTPUT(L"ListenerExists is still true for %s.", name.c_str());
        }
        VERIFY_IS_TRUE(noneListening);

        LOG_OUTPUT(L"Events raised from a sender that raised nothing before do not reach the removed handler.");
        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(senders[mappingCount]);
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                for (const auto& mapping : c_eventMappings)
                {
                    peer->RaiseAutomationEvent(mapping.xamlEvent);
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        const bool anyReceived = handler->WaitFor([afterUnsubscribeId](const std::vector<UiaEventRecord>& records)
        {
            return !RecordsFromSender(records, afterUnsubscribeId).empty();
        }, std::chrono::milliseconds(1000));
        LOG_OUTPUT(L"Events received from %s: %u.", afterUnsubscribeId, static_cast<unsigned int>(RecordsFromSender(handler->Snapshot(), afterUnsubscribeId).size()));
        VERIFY_IS_FALSE(anyReceived);
    }

    void UIAWindowEventMappingIntegrationTests::VerifyTextEditAndNotificationEventsUseEventsSource()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ proxy = nullptr;
        xaml_controls::Button^ target = nullptr;
        xaml_automation_peers::AutomationPeer^ proxyPeer = nullptr;
        wrl::ComPtr<IUIAutomation> automation;
        auto handler = RecordingUiaEventHandler::Create();

        auto releaseObjects = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                automation = nullptr;
            });
            RunOnUIThread([&]()
            {
                proxyPeer = nullptr;
                proxy = nullptr;
                target = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            proxy = ref new xaml_controls::Button();
            proxy->Content = L"Proxy";
            xaml_automation::AutomationProperties::SetAutomationId(proxy, L"ProxySource");
            target = ref new xaml_controls::Button();
            target->Content = L"Target";
            xaml_automation::AutomationProperties::SetAutomationId(target, L"RealTarget");
            panel->Children->Append(proxy);
            panel->Children->Append(target);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool subscribed = false;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
            wrl::ComPtr<IUIAutomation3> automation3;
            wrl::ComPtr<IUIAutomation5> automation5;
            VERIFY_SUCCEEDED(automation.As(&automation3));
            VERIFY_SUCCEEDED(automation.As(&automation5));
            if (!automation3 || !automation5)
            {
                return;
            }
            VERIFY_SUCCEEDED(automation3->AddTextEditTextChangedEventHandler(host.Get(), TreeScope_Subtree, TextEditChangeType_AutoCorrect, cacheRequest.Get(), handler.Get()));
            VERIFY_SUCCEEDED(automation5->AddNotificationEventHandler(host.Get(), TreeScope_Subtree, cacheRequest.Get(), handler.Get()));
            subscribed = true;
        });
        if (!subscribed)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The TextEdit TextChanged subscription is reported by ListenerExists, the unsubscribed ConversionTargetChanged is not.");
        bool textEditListening = false;
        bool conversionListening = true;
        const auto deadline = std::chrono::steady_clock::now() + c_listenerTimeout;
        while (std::chrono::steady_clock::now() < deadline)
        {
            RunOnUIThread([&]()
            {
                textEditListening = xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::TextEditTextChanged);
                conversionListening = xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::ConversionTargetChanged);
            });
            if (textEditListening)
            {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        VERIFY_IS_TRUE(textEditListening);
        VERIFY_IS_FALSE(conversionListening);

        RunOnUIThread([&]()
        {
            proxyPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(proxy);
            auto targetPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(target);
            VERIFY_IS_NOT_NULL(proxyPeer);
            VERIFY_IS_NOT_NULL(targetPeer);
            if (!proxyPeer || !targetPeer)
            {
                return;
            }
            proxyPeer->EventsSource = targetPeer;

            auto changedData = ref new Platform::Collections::Vector<Platform::String^>();
            changedData->Append(L"Corrected");
            proxyPeer->RaiseTextEditTextChangedEvent(xaml_automation::AutomationTextEditChangeType::AutoCorrect, changedData->GetView());
            proxyPeer->RaiseNotificationEvent(
                xaml_automation_peers::AutomationNotificationKind::ActionCompleted,
                xaml_automation_peers::AutomationNotificationProcessing::ImportantMostRecent,
                L"Saved",
                L"SaveActivity");
        });

        const bool received = handler->WaitFor([](const std::vector<UiaEventRecord>& records)
        {
            return HasEvent(records, UiaEventKind::TextEditTextChanged, 0, nullptr) && HasEvent(records, UiaEventKind::Notification, 0, nullptr);
        }, c_eventTimeout);
        VERIFY_IS_TRUE(received);

        const auto records = handler->Snapshot();
        bool sawTextEdit = false;
        bool sawNotification = false;
        for (const auto& record : records)
        {
            LOG_OUTPUT(L"Event kind %d from \"%s\", text \"%s\", type %d.", static_cast<int>(record.kind), record.senderAutomationId.c_str(), record.text.c_str(), record.changeType);
            // The EventsSource replaces the raising peer as the sender of both events.
            VerifyTextEquals(L"RealTarget", record.senderAutomationId);
            if (record.kind == UiaEventKind::TextEditTextChanged)
            {
                sawTextEdit = true;
                VERIFY_ARE_EQUAL(static_cast<int>(TextEditChangeType_AutoCorrect), record.changeType);
                VerifyTextEquals(L"Corrected", record.text);
            }
            else if (record.kind == UiaEventKind::Notification)
            {
                sawNotification = true;
                VERIFY_ARE_EQUAL(static_cast<int>(NotificationKind_ActionCompleted), record.changeType);
                VERIFY_ARE_EQUAL(static_cast<int>(NotificationProcessing_ImportantMostRecent), record.processing);
                VerifyTextEquals(L"Saved", record.text);
                VerifyTextEquals(L"SaveActivity", record.activityId);
            }
        }
        VERIFY_IS_TRUE(sawTextEdit);
        VERIFY_IS_TRUE(sawNotification);
    }

    void UIAWindowEventMappingIntegrationTests::VerifyNotificationEventsFollowReassignedEventsSource()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ proxy = nullptr;
        xaml_controls::Button^ target = nullptr;
        xaml_automation_peers::AutomationPeer^ proxyPeer = nullptr;
        xaml_automation_peers::AutomationPeer^ targetPeer = nullptr;
        wrl::ComPtr<IUIAutomation> automation;
        auto handler = RecordingUiaEventHandler::Create();

        auto releaseObjects = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                automation = nullptr;
            });
            RunOnUIThread([&]()
            {
                targetPeer = nullptr;
                proxyPeer = nullptr;
                proxy = nullptr;
                target = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            proxy = ref new xaml_controls::Button();
            proxy->Content = L"Proxy";
            xaml_automation::AutomationProperties::SetAutomationId(proxy, L"ProxySource");
            target = ref new xaml_controls::Button();
            target->Content = L"Target";
            xaml_automation::AutomationProperties::SetAutomationId(target, L"RealTarget");
            panel->Children->Append(proxy);
            panel->Children->Append(target);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool subscribed = false;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
            wrl::ComPtr<IUIAutomation3> automation3;
            wrl::ComPtr<IUIAutomation5> automation5;
            VERIFY_SUCCEEDED(automation.As(&automation3));
            VERIFY_SUCCEEDED(automation.As(&automation5));
            if (!automation3 || !automation5)
            {
                return;
            }
            // The TextEdit subscription is only used to tell when the provider knows about the subscriptions.
            VERIFY_SUCCEEDED(automation3->AddTextEditTextChangedEventHandler(host.Get(), TreeScope_Subtree, TextEditChangeType_AutoCorrect, cacheRequest.Get(), handler.Get()));
            VERIFY_SUCCEEDED(automation5->AddNotificationEventHandler(host.Get(), TreeScope_Subtree, cacheRequest.Get(), handler.Get()));
            subscribed = true;
        });
        if (!subscribed)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        bool listening = false;
        const auto deadline = std::chrono::steady_clock::now() + c_listenerTimeout;
        while (!listening && std::chrono::steady_clock::now() < deadline)
        {
            RunOnUIThread([&]() { listening = xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::TextEditTextChanged); });
            if (!listening)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
        VERIFY_IS_TRUE(listening);

        // Sets the events source of the proxy peer (twice, as item peers do on every children enumeration), raises a
        // notification on the proxy peer and returns the AutomationId of the element UIA reports it for.
        auto raiseWithEventsSource = [&](bool useTarget, const wchar_t* displayString)
        {
            bool getterMatches = false;
            RunOnUIThread([&]()
            {
                proxyPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(proxy);
                targetPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(target);
                auto source = useTarget ? targetPeer : nullptr;
                proxyPeer->EventsSource = source;
                proxyPeer->EventsSource = source;
                getterMatches = source ? AreSameObject(proxyPeer->EventsSource, source) : proxyPeer->EventsSource == nullptr;
                proxyPeer->RaiseNotificationEvent(
                    xaml_automation_peers::AutomationNotificationKind::ActionCompleted,
                    xaml_automation_peers::AutomationNotificationProcessing::All,
                    ref new Platform::String(displayString),
                    L"EventsSourceActivity");
            });
            VERIFY_IS_TRUE(getterMatches);

            std::wstring sender;
            const bool received = handler->WaitFor([&](const std::vector<UiaEventRecord>& records)
            {
                for (const auto& record : records)
                {
                    if (record.kind == UiaEventKind::Notification && record.text == displayString)
                    {
                        sender = record.senderAutomationId;
                        return true;
                    }
                }
                return false;
            }, c_eventTimeout);
            VERIFY_IS_TRUE(received);
            LOG_OUTPUT(L"Notification \"%s\" reported for \"%s\".", displayString, sender.c_str());
            return sender;
        };

        VerifyTextEquals(L"RealTarget", raiseWithEventsSource(true, L"First"));
        VerifyTextEquals(L"ProxySource", raiseWithEventsSource(false, L"Cleared"));
        VerifyTextEquals(L"RealTarget", raiseWithEventsSource(true, L"Restored"));
    }

    void UIAWindowEventMappingIntegrationTests::VerifyFocusChangedRaisedOnWindowForPageWithoutFocusableElement()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ seed = nullptr;
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<IUIAutomationElement> host;
        auto handler = RecordingUiaEventHandler::Create();

        auto releaseObjects = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                host = nullptr;
                automation = nullptr;
            });
            RunOnUIThread([&]()
            {
                seed = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            seed = ref new xaml_controls::Button();
            seed->Content = L"Seed";
            TestServices::WindowHelper->WindowContent = seed;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Give the XAML content keyboard focus so the window itself is focused when the Page loads.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(seed->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            host = GetHostElement(automation.Get());
            auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
            VERIFY_SUCCEEDED(automation->AddFocusChangedEventHandler(cacheRequest.Get(), handler.Get()));
        });
        if (!host)
        {
            return;
        }

        bool listening = false;
        const auto deadline = std::chrono::steady_clock::now() + c_listenerTimeout;
        while (!listening && std::chrono::steady_clock::now() < deadline)
        {
            RunOnUIThread([&]()
            {
                listening = xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::AutomationFocusChanged);
            });
            if (!listening)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
        VERIFY_IS_TRUE(listening);
        TestServices::WindowHelper->WaitForIdle();
        handler->Clear();

        RunOnUIThread([&]()
        {
            auto page = ref new xaml_controls::Page();
            auto text = ref new xaml_controls::TextBlock();
            text->Text = L"Nothing on this page can take focus";
            xaml_automation::AutomationProperties::SetAutomationId(text, L"PageText");
            page->Content = text;
            TestServices::WindowHelper->WindowContent = page;
        });
        TestServices::WindowHelper->WaitForIdle();

        const bool received = handler->WaitFor([](const std::vector<UiaEventRecord>& records)
        {
            return HasEvent(records, UiaEventKind::FocusChanged, 0, nullptr);
        }, c_eventTimeout);
        VERIFY_IS_TRUE(received);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            // The XAML window is the nearest ancestor of the Page content that has its own native window (the XAML
            // island window that hosts the content), or the host element.
            wrl::ComPtr<IUIAutomationElement> xamlWindowElement;
            UIA_HWND xamlWindow = nullptr;
            auto pageText = FindByAutomationId(automation.Get(), host.Get(), L"PageText");
            VERIFY_IS_NOT_NULL(pageText.Get());
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
            if (pageText && walker)
            {
                wrl::ComPtr<IUIAutomationElement> current = pageText;
                for (int depth = 0; depth < 20 && !xamlWindowElement; ++depth)
                {
                    wrl::ComPtr<IUIAutomationElement> parent;
                    if (FAILED(walker->GetParentElement(current.Get(), &parent)) || !parent)
                    {
                        break;
                    }
                    UIA_HWND parentWindow = nullptr;
                    if (SUCCEEDED(parent->get_CurrentNativeWindowHandle(&parentWindow)) && parentWindow != nullptr)
                    {
                        xamlWindowElement = parent;
                        xamlWindow = parentWindow;
                    }
                    current = parent;
                }
            }
            LOG_OUTPUT(L"Nearest windowed ancestor of the Page content: window 0x%p, \"%s\".", xamlWindow, GetCurrentName(xamlWindowElement.Get()).c_str());
            VERIFY_IS_NOT_NULL(xamlWindowElement.Get());

            const auto records = handler->Snapshot();
            bool windowReported = false;
            for (const auto& record : records)
            {
                if (record.kind == UiaEventKind::FocusChanged && record.sender)
                {
                    const bool isHost = AreSameElement(automation.Get(), record.sender.Get(), host.Get());
                    UIA_HWND senderWindow = nullptr;
                    CONTROLTYPEID controlType = 0;
                    record.sender->get_CurrentNativeWindowHandle(&senderWindow);
                    record.sender->get_CurrentControlType(&controlType);
                    const bool isXamlWindow = (xamlWindowElement && AreSameElement(automation.Get(), record.sender.Get(), xamlWindowElement.Get())) ||
                        (senderWindow != nullptr && senderWindow == xamlWindow);
                    LOG_OUTPUT(L"Focus-changed event from \"%s\" \"%s\", control type %d, window 0x%p (host element: %d, XAML window: %d).",
                        record.senderAutomationId.c_str(), GetCurrentName(record.sender.Get()).c_str(), static_cast<int>(controlType), senderWindow, isHost ? 1 : 0, isXamlWindow ? 1 : 0);
                    windowReported = windowReported || isHost || isXamlWindow;
                }
            }
            // The Page has nothing to focus, so the focus-changed event that tells clients to refresh is raised on the
            // XAML window itself.
            VERIFY_IS_TRUE(windowReported);
        });
    }

    void UIAWindowEventMappingIntegrationTests::VerifyPropertyAndStructureChangedRaisedAsAutomationEvents()
    {
        TestCleanupWrapper cleanup;
        std::vector<xaml_controls::Button^> senders;
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<IUIAutomationElement> host;
        auto handler = RecordingUiaEventHandler::Create();

        auto releaseObjects = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                host = nullptr;
                automation = nullptr;
            });
            RunOnUIThread([&]()
            {
                senders.clear();
            });
        });

        struct Raised
        {
            const wchar_t* name;
            AutomationEvents xamlEvent;
            bool listening;
            HRESULT result;
        };
        Raised raised[] =
        {
            { L"PropertyChanged", AutomationEvents::PropertyChanged, false, E_PENDING },
            { L"StructureChanged", AutomationEvents::StructureChanged, false, E_PENDING },
        };

        RunOnUIThread([&]()
        {
            std::vector<std::wstring> ids;
            for (const auto& entry : raised)
            {
                ids.push_back(entry.name);
            }
            senders = CreateSenderButtons(ids);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A UIA client subscribes to property-changed and structure-changed events, so XAML reports listeners for both.");
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            host = GetHostElement(automation.Get());
            if (!host)
            {
                return;
            }
            PROPERTYID nameProperty = UIA_NamePropertyId;
            VERIFY_SUCCEEDED(automation->AddPropertyChangedEventHandlerNativeArray(host.Get(), TreeScope_Subtree, nullptr, handler.Get(), &nameProperty, 1));
            VERIFY_SUCCEEDED(automation->AddStructureChangedEventHandler(host.Get(), TreeScope_Subtree, nullptr, handler.Get()));
        });
        if (!host)
        {
            return;
        }

        // UIA notifies XAML about added subscriptions asynchronously to the client call; wait (bounded) for both.
        const auto deadline = std::chrono::steady_clock::now() + c_listenerTimeout;
        for (;;)
        {
            bool allListening = true;
            RunOnUIThread([&]()
            {
                for (auto& entry : raised)
                {
                    entry.listening = xaml_automation_peers::AutomationPeer::ListenerExists(entry.xamlEvent);
                    allListening = allListening && entry.listening;
                }
            });
            if (allListening || std::chrono::steady_clock::now() > deadline)
            {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < ARRAYSIZE(raised); ++i)
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(senders[i]);
                try
                {
                    peer->RaiseAutomationEvent(raised[i].xamlEvent);
                    raised[i].result = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    raised[i].result = e->HResult;
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        for (const auto& entry : raised)
        {
            LOG_OUTPUT(L"%s: listener reported %d; RaiseAutomationEvent returned 0x%08X.", entry.name, entry.listening, static_cast<unsigned int>(entry.result));
            VERIFY_IS_TRUE(entry.listening, entry.name);
            VERIFY_ARE_EQUAL(S_OK, entry.result, entry.name);
        }
    }
} } } } } }
