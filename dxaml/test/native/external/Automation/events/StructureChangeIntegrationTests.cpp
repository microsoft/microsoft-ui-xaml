// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "StructureChangeIntegrationTests.h"
#include <AutomationClient\AutomationEventHandler.h>

#include <XamlTailored.h>

#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <RuntimeEnabledFeaturesEnum.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace
{
    // Must run on the UI thread. A small Button with an automation id.
    xaml_controls::Button^ MakeStructureTestButton(const wchar_t* automationId)
    {
        auto button = ref new xaml_controls::Button();
        button->Width = 100;
        button->Height = 30;
        xaml_automation::AutomationProperties::SetAutomationId(button, ref new Platform::String(automationId));
        return button;
    }

    struct ParentWithChildren
    {
        xaml_controls::Button^ parent = nullptr;
        xaml_controls::StackPanel^ panel = nullptr;
    };

    // Must run on the UI thread. A Button parent (with a peer) whose content is a StackPanel of Button children.
    ParentWithChildren MakeParentWithChildren(const wchar_t* parentId, std::initializer_list<const wchar_t*> childIds)
    {
        ParentWithChildren result;
        result.parent = MakeStructureTestButton(parentId);
        result.parent->Width = 200;
        result.parent->Height = 120;
        result.panel = ref new xaml_controls::StackPanel();
        for (auto childId : childIds)
        {
            result.panel->Children->Append(MakeStructureTestButton(childId));
        }
        result.parent->Content = result.panel;
        return result;
    }

    // Must run on the UI thread. Appends such a parent to the root and returns its StackPanel.
    xaml_controls::StackPanel^ AppendParentWithChildren(xaml_controls::StackPanel^ root, const wchar_t* parentId, std::initializer_list<const wchar_t*> childIds)
    {
        auto parentWithChildren = MakeParentWithChildren(parentId, childIds);
        root->Children->Append(parentWithChildren.parent);
        return parentWithChildren.panel;
    }

    // Lets mock UIA clients listen, walks the client to every element with the given automation ids (which creates their
    // peers and records their parents) and subscribes the client's handler to the StructureChanged events of the window.
    // Verifies on the test thread that every element was found and the subscription succeeded.
    void StartStructureChangedListening(UiaCoverage::UiaClientScope& client, std::initializer_list<const wchar_t*> automationIds)
    {
        RunOnUIThread([&]()
        {
            Platform::Object^ uiaWindow = nullptr;
            TestServices::WindowHelper->GetUIAWindow(&uiaWindow);
            TestServices::Utilities->SetMockUIAClientsListening();
        });

        std::vector<std::wstring> missing(automationIds.begin(), automationIds.end());
        HRESULT subscribed = E_PENDING;
        client.Run([&](IUIAutomation* automation, IUIAutomationElement* host, UiaCoverage::RecordingUiaEventHandler* handler)
        {
            missing.clear();
            for (auto automationId : automationIds)
            {
                if (UiaCoverage::FindByAutomationId(automation, host, automationId).Get() == nullptr)
                {
                    missing.push_back(automationId);
                }
            }

            auto cacheRequest = UiaCoverage::CreateAutomationIdCacheRequest(automation);
            subscribed = automation->AddStructureChangedEventHandler(host, TreeScope_Subtree, cacheRequest.Get(), handler);
        });
        for (const auto& automationId : missing)
        {
            LOG_OUTPUT(L"The UIA client did not find '%s'.", automationId.c_str());
        }
        VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(missing.size()));
        VERIFY_SUCCEEDED(subscribed);
        TestServices::WindowHelper->WaitForIdle();
        client.Handler()->Clear();
    }

    // Creates a handler for one check and starts listening with it. An event that arrives late, after the check, only reaches
    // the handler of that check.
    wrl::ComPtr<AutomationClient::AutomationStructureChangeHandler> StartListening(
        const std::shared_ptr<AutomationClient::AutomationClientManager>& clientManager,
        StructureChangeType eventType,
        const std::wstring& senderNamePrefix = std::wstring())
    {
        wrl::ComPtr<AutomationClient::AutomationStructureChangeHandler> handler;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            handler.Attach(new AutomationClient::AutomationStructureChangeHandler(clientManager, std::make_shared<Event>(), TreeScope_Subtree, eventType, senderNamePrefix));
            handler->AttachEventHandler();
        });
        return handler;
    }

    // A name prefix that no element of another application or test process has.
    std::wstring CreateUniqueNamePrefix()
    {
        GUID id = {};
        VERIFY_SUCCEEDED(::CoCreateGuid(&id));
        wchar_t text[40] = {};
        VERIFY_IS_TRUE(::StringFromGUID2(id, text, ARRAYSIZE(text)) > 0);
        return std::wstring(L"Quiet") + text;
    }

    void LogStructureChanges(UiaCoverage::RecordingUiaEventHandler* handler)
    {
        for (const auto& record : handler->Snapshot())
        {
            if (record.kind == UiaCoverage::UiaEventKind::StructureChanged)
            {
                LOG_OUTPUT(L"  StructureChanged type %d from '%s'", record.changeType, record.senderAutomationId.c_str());
            }
        }
    }}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Events {

    bool StructureChangeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }
     
    bool StructureChangeIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool StructureChangeIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void StructureChangeIntegrationTests::VerifyStructureChangeEvents()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ button;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestStructureChangeEvents";
        uiaInfo.m_AutomationID = L"TestStructureChangeEvents";
        uiaInfo.m_cType = UIA_ButtonControlTypeId;
        RunOnUIThread([&]()
        {
            xaml_controls::Button^ childButton = ref new xaml_controls::Button();
            button = ref new xaml_controls::Button();
            button->Height = 150;
            button->Width = 150;
            childButton->Height = 100;
            childButton->Width = 100;
            childButton->Content = L"Hello";
            button->Content = childButton;

            xaml_automation::AutomationProperties::SetName(button, ref new Platform::String(uiaInfo.m_Name));

            TestServices::WindowHelper->WindowContent = button;
        });

        TestServices::WindowHelper->WaitForIdle();
        WEX::Logging::Log::Comment(L"Added Button to Visual Tree");
        
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
            wrl::ComPtr<AutomationClient::AutomationStructureChangeHandler> spAutomationStructureChangeHandler;

            xaml_automation_peers::AutomationPeer^ buttonAP;
            RunOnUIThread([&]()
            {
                buttonAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
            });
            
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildAdded");
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildAdded);
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildAdded, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildRemoved");
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved);

            xaml_automation_peers::AutomationPeer^ childButtonAP;
            RunOnUIThread([&]()
            {
                childButtonAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(static_cast<xaml_controls::Button^>(button->Content));
                button->Content = nullptr;
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildRemoved, childButtonAP);
            });
            
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernInvalidated");
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenInvalidated);
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenInvalidated, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernBulkAdded");
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenBulkAdded);
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenBulkAdded, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernBulkRemoved");
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenBulkRemoved);
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenBulkRemoved, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernReordered");
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenReordered);
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenReordered, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();
        });
    }

    void StructureChangeIntegrationTests::VerifyAutomaticStructureChangedEvents()
    {
        TestCleanupWrapper cleanup([]()
        {
            RunOnUIThread([&]()
            {
                TestServices::Utilities->ClearMockUIAClientsListening();
            });

            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        xaml_controls::StackPanel^ enteringPanel;
        xaml_controls::StackPanel^ togglingPanel;
        xaml_controls::StackPanel^ reparentSourcePanel;
        xaml_controls::StackPanel^ reparentTargetPanel;
        xaml_controls::StackPanel^ leavingPanel;
        xaml_controls::StackPanel^ bulkPanel;
        xaml_controls::StackPanel^ invalidatedPanel;
        xaml_controls::StackPanel^ quietStackPanel;
        xaml_controls::TextBlock^ quietNewChild;
        wrl::ComPtr<AutomationClient::AutomationStructureChangeHandler> spAutomationStructureChangeHandler;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestStructureChangeEvents";
        uiaInfo.m_AutomationID = L"TestStructureChangeEvents";
        uiaInfo.m_cType = UIA_ButtonControlTypeId;

        // UI Automation delivers events asynchronously and more than once, and an event of one step can arrive during a later
        // step. Every step therefore only counts events from its own elements, which it finds by their name. An event that
        // an element raises in one step is not expected from the same element again. The steps that verify that nothing is
        // raised share the elements whose names start with this prefix. Two steps listen to the whole desktop, so the prefix is
        // different in every run: an element of another application must not match it.
        const std::wstring quietPrefix = CreateUniqueNamePrefix();
        const std::wstring quietNewChildName = quietPrefix + L"NewChild";

        RunOnUIThread([&]()
        {
            xaml_automation_peers::AutomationPeer^ automationPeer;
            xaml_controls::Button^ uiAutomationElement = ref new xaml_controls::Button();
            xaml_controls::StackPanel^ body = ref new xaml_controls::StackPanel();
            body->Orientation = xaml_controls::Orientation::Horizontal;

            // The Button is the sender of all events except ChildAdded, whose sender is the new child.
            auto appendSubtree = [&](Platform::String^ name, Platform::String^ childName)
            {
                auto panel = ref new xaml_controls::StackPanel();
                if (childName)
                {
                    auto child = ref new xaml_controls::TextBlock();
                    child->Text = childName;
                    panel->Children->Append(child);
                    // ChildRemoved is only raised for elements that have an automation peer.
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(child);
                }
                auto button = ref new xaml_controls::Button();
                xaml_automation::AutomationProperties::SetName(button, name);
                button->Content = panel;
                body->Children->Append(button);
                return panel;
            };
            enteringPanel = appendSubtree(L"EnteringParent", nullptr);
            togglingPanel = appendSubtree(L"TogglingParent", L"TogglingChild");
            reparentSourcePanel = appendSubtree(L"ReparentSource", L"ReparentedChild");
            reparentTargetPanel = appendSubtree(L"ReparentTarget", nullptr);
            leavingPanel = appendSubtree(L"LeavingParent", L"LeavingChild");
            bulkPanel = appendSubtree(L"BulkParent", nullptr);
            invalidatedPanel = appendSubtree(L"InvalidatedParent", nullptr);
            quietStackPanel = appendSubtree(ref new Platform::String((quietPrefix + L"Subtree").c_str()), ref new Platform::String((quietPrefix + L"Child").c_str()));

            xaml_automation::AutomationProperties::SetName(uiAutomationElement, ref new Platform::String(uiaInfo.m_Name));
            automationPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(uiAutomationElement);

            uiAutomationElement->Content = body;
            TestServices::WindowHelper->WindowContent = uiAutomationElement;
            TestServices::Utilities->SetMockUIAClientsListening();
        });
        TestServices::WindowHelper->WaitForIdle();

        auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

        WEX::Logging::Log::Comment(L"Verifying ChildAdded when entering.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildAdded, L"EnteringChild");

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "EnteringChild";
                enteringPanel->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved when toggling Visibility.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved, L"TogglingParent");

            RunOnUIThread([&]()
            {
                togglingPanel->Visibility = xaml::Visibility::Collapsed;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded when toggling Visibility.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildAdded, L"TogglingChild");

            RunOnUIThread([&]()
            {
                togglingPanel->Visibility = xaml::Visibility::Visible;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded when reparenting.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildAdded, L"ReparentedChild");

            RunOnUIThread([&]()
            {
                auto child = reparentSourcePanel->Children->GetAt(0);
                reparentSourcePanel->Children->RemoveAt(0);
                reparentTargetPanel->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved when reparenting.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved, L"ReparentTarget");

            RunOnUIThread([&]()
            {
                auto child = reparentTargetPanel->Children->GetAt(0);
                reparentTargetPanel->Children->RemoveAt(0);
                reparentSourcePanel->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded does not fire when toggling Visibility twice during the same tick.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildAdded, quietPrefix);

            RunOnUIThread([&]()
            {
                quietStackPanel->Visibility = xaml::Visibility::Collapsed;
                quietStackPanel->Visibility = xaml::Visibility::Visible;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved does not fire when toggling Visibility twice during the same tick.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved, quietPrefix);

            RunOnUIThread([&]()
            {
                quietStackPanel->Visibility = xaml::Visibility::Collapsed;
                quietStackPanel->Visibility = xaml::Visibility::Visible;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved when leaving.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved, L"LeavingParent");

            RunOnUIThread([&]()
            {
                leavingPanel->Children->Clear();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        // A removed element is no longer below the test's root element, so a client that listens there does not get its
        // events. This step and the next one therefore listen to the whole desktop. Other applications raise events there
        // too, and their elements can be gone by the time the client reads the name, so unknown senders do not count. The
        // variable quietNewChild keeps the child alive, so that its own name can be read.
        auto spDesktopClientManager = std::make_shared<AutomationClient::AutomationClientManager>();
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomation> automation;
            spDesktopClientManager->GetAutomation(&automation);
            wrl::ComPtr<IUIAutomationElement> desktop;
            LogThrow_IfFailed(automation->GetRootElement(&desktop));
            spDesktopClientManager->SetCurrentUIAutomationElement(desktop.Get());
        });

        WEX::Logging::Log::Comment(L"Verifying ChildAdded does not fire when entering and leaving during the same tick.");
        {
            spAutomationStructureChangeHandler = StartListening(spDesktopClientManager, StructureChangeType::StructureChangeType_ChildAdded, quietPrefix);

            RunOnUIThread([&]()
            {
                quietNewChild = ref new xaml_controls::TextBlock();
                quietNewChild->Text = ref new Platform::String(quietNewChildName.c_str());
                quietStackPanel->Children->Append(quietNewChild);
                quietStackPanel->Children->RemoveAtEnd();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister(false /* failOnUnknownSender */);
            });
        }

        WEX::Logging::Log::Comment(L"Raising ChildAdded for the removed child, to show that the previous step would have noticed it.");
        {
            spAutomationStructureChangeHandler = StartListening(spDesktopClientManager, StructureChangeType::StructureChangeType_ChildAdded, quietNewChildName);

            RunOnUIThread([&]()
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(quietNewChild);
                peer->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildAdded, nullptr);
            });

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved does not fire when entering and leaving during the same tick.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved, quietPrefix);

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = ref new Platform::String(quietNewChildName.c_str());
                quietStackPanel->Children->Append(child);
                quietStackPanel->Children->RemoveAtEnd();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved in the quiet subtree, to show that its events are counted.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildRemoved, quietPrefix);

            RunOnUIThread([&]()
            {
                quietStackPanel->Visibility = xaml::Visibility::Collapsed;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildBulkAdded.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenBulkAdded, L"BulkParent");

            RunOnUIThread([&]()
            {
                for (int i = 0; i < 25; i++)
                {
                    xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                    child->Text = "hello";
                    bulkPanel->Children->Append(child);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildBulkRemoved.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenBulkRemoved, L"BulkParent");

            RunOnUIThread([&]()
            {
                bulkPanel->Children->Clear();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildrenInvalidated.");
        {
            spAutomationStructureChangeHandler = StartListening(spAutomationClientManager, StructureChangeType::StructureChangeType_ChildrenInvalidated, L"InvalidatedParent");

            RunOnUIThread([&]()
            {
                for (int i = 0; i < 15; i++)
                {
                    xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                    child->Text = "hello";
                    invalidatedPanel->Children->Append(child);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                invalidatedPanel->Children->Clear();

                for (int i = 0; i < 15; i++)
                {
                    xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                    child->Text = "hello";
                    invalidatedPanel->Children->Append(child);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }
    }

    void StructureChangeIntegrationTests::VerifyRemoveAndReinsertInSameTurnRaisesNoStructureChange()
    {
        TestCleanupWrapper cleanup([]()
        {
            RunOnUIThread([&]()
            {
                TestServices::Utilities->ClearMockUIAClientsListening();
            });

            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        // Two parents with a Button peer each. ParentA's child ChildA1 is removed and inserted again in one turn; ParentB's
        // child ChildB1 is removed in the same turn (the positive control). ChildA2 and ChildB2 are bystanders.
        xaml_controls::StackPanel^ panelA = nullptr;
        xaml_controls::StackPanel^ panelB = nullptr;
        xaml_controls::Button^ childA1 = nullptr;
        xaml_controls::Button^ childA2 = nullptr;
        auto releaseObjects = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                panelA = nullptr;
                panelB = nullptr;
                childA1 = nullptr;
                childA2 = nullptr;
            });
        });
        UiaCoverage::UiaClientScope client;
        auto handler = client.Handler();

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            panelA = AppendParentWithChildren(root, L"ParentA", { L"ChildA1", L"ChildA2" });
            childA1 = safe_cast<xaml_controls::Button^>(panelA->Children->GetAt(0));
            childA2 = safe_cast<xaml_controls::Button^>(panelA->Children->GetAt(1));
            panelB = AppendParentWithChildren(root, L"ParentB", { L"ChildB1", L"ChildB2" });

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A UIA client walks to every element, which creates the peers and records their parents, then listens for StructureChanged events.");
        StartStructureChangedListening(client, { L"ParentA", L"ChildA1", L"ChildA2", L"ParentB", L"ChildB1", L"ChildB2" });

        LOG_OUTPUT(L"One turn: remove ChildA1 and insert it again at the same index (under test), and remove ChildB1 (positive control).");
        RunOnUIThread([&]()
        {
            panelA->Children->RemoveAt(0);
            panelA->Children->InsertAt(0, childA1);
            panelB->Children->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();

        // What the control proves: the structure changes of one turn are registered while that turn's tree changes and
        // render walk run, and they are raised together from the same UI-thread flush at the end of the walk
        // (`RaiseStructureChangedEvents`). Receiving ChildRemoved from ParentB therefore means the flush happened, so a
        // ChildRemoved from ParentA or a ChildAdded from ChildA1 of this turn would have been raised in it too; the
        // checks below only look at what the client has received, and a regression that stops the cancellation would
        // be raised in that same flush (the separate-turns part shows both events are reported when not cancelled).
        const std::chrono::milliseconds timeout(15000);
        const bool controlReceived = handler->WaitFor([](const std::vector<UiaCoverage::UiaEventRecord>& records)
        {
            return UiaCoverage::HasStructureChange(records, StructureChangeType_ChildRemoved, L"ParentB");
        }, timeout);
        VERIFY_IS_TRUE(controlReceived);

        // Delivery to the client is asynchronous, so give events of that flush that are still in flight more time: a
        // later turn adds a sentinel child to ParentB, and the negatives are checked once its ChildAdded has arrived too.
        RunOnUIThread([&]()
        {
            panelB->Children->Append(MakeStructureTestButton(L"SentinelB"));
        });
        TestServices::WindowHelper->WaitForIdle();
        const bool sentinelReceived = handler->WaitFor([](const std::vector<UiaCoverage::UiaEventRecord>& records)
        {
            return UiaCoverage::HasStructureChange(records, StructureChangeType_ChildAdded, L"SentinelB");
        }, timeout);
        VERIFY_IS_TRUE(sentinelReceived);

        const auto records = handler->Snapshot();
        LOG_OUTPUT(L"Received %u StructureChanged event(s).", static_cast<unsigned int>(records.size()));
        VERIFY_IS_FALSE(UiaCoverage::HasStructureChange(records, StructureChangeType_ChildRemoved, L"ParentA"));
        VERIFY_IS_FALSE(UiaCoverage::HasStructureChange(records, StructureChangeType_ChildAdded, L"ChildA1"));

        LOG_OUTPUT(L"In separate turns the same removal and insertion of ChildA1 are reported: ChildRemoved from ParentA, then ChildAdded from ChildA1.");
        RunOnUIThread([&]()
        {
            panelA->Children->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            panelA->Children->InsertAt(0, childA1);
        });
        TestServices::WindowHelper->WaitForIdle();
        const bool separateTurnsReceived = handler->WaitFor([](const std::vector<UiaCoverage::UiaEventRecord>& afterSeparateTurns)
        {
            return UiaCoverage::HasStructureChange(afterSeparateTurns, StructureChangeType_ChildRemoved, L"ParentA") &&
                UiaCoverage::HasStructureChange(afterSeparateTurns, StructureChangeType_ChildAdded, L"ChildA1");
        }, timeout);
        VERIFY_IS_TRUE(separateTurnsReceived);
    }

    void StructureChangeIntegrationTests::VerifyRemovalsFromSeveralParentsInOneTurnRaiseChildRemovedFromEach()
    {
        TestCleanupWrapper cleanup([]()
        {
            RunOnUIThread([&]()
            {
                TestServices::Utilities->ClearMockUIAClientsListening();
            });

            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::StackPanel^ panelA = nullptr;
        xaml_controls::StackPanel^ panelB = nullptr;
        xaml_controls::StackPanel^ panelC = nullptr;
        xaml_controls::StackPanel^ panelNew = nullptr;
        auto releaseObjects = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                root = nullptr;
                panelA = nullptr;
                panelB = nullptr;
                panelC = nullptr;
                panelNew = nullptr;
            });
        });
        UiaCoverage::UiaClientScope client;
        auto handler = client.Handler();
        const std::chrono::milliseconds timeout(15000);

        // Three Button parents with Button children; a fourth parent is added later.
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            panelA = AppendParentWithChildren(root, L"ParentA", { L"ChildA1" });
            panelB = AppendParentWithChildren(root, L"ParentB", { L"ChildB1", L"ChildB2" });
            panelC = AppendParentWithChildren(root, L"ParentC", { L"ChildC1" });
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        StartStructureChangedListening(client, { L"ParentA", L"ChildA1", L"ParentB", L"ChildB1", L"ChildB2", L"ParentC", L"ChildC1" });

        LOG_OUTPUT(L"Removing a child of ParentB reports ChildRemoved from ParentB.");
        RunOnUIThread([&]()
        {
            panelB->Children->RemoveAt(1);
        });
        TestServices::WindowHelper->WaitForIdle();
        const bool firstRemovalReceived = handler->WaitFor([](const std::vector<UiaCoverage::UiaEventRecord>& records)
        {
            return UiaCoverage::HasStructureChange(records, StructureChangeType_ChildRemoved, L"ParentB");
        }, timeout);
        LogStructureChanges(handler);
        VERIFY_IS_TRUE(firstRemovalReceived);
        handler->Clear();

        LOG_OUTPUT(L"One turn inserts a new parent before the others, adds a child to it and a child to each of the three parents: every new child reports ChildAdded.");
        RunOnUIThread([&]()
        {
            auto parentNew = MakeParentWithChildren(L"ParentNew", {});
            panelNew = parentNew.panel;
            root->Children->InsertAt(0, parentNew.parent);
            panelNew->Children->Append(MakeStructureTestButton(L"ChildNew1"));
            panelA->Children->Append(MakeStructureTestButton(L"ExtraA"));
            panelB->Children->Append(MakeStructureTestButton(L"ExtraB"));
            panelC->Children->Append(MakeStructureTestButton(L"ExtraC"));
        });
        TestServices::WindowHelper->WaitForIdle();
        const bool addedReceived = handler->WaitFor([](const std::vector<UiaCoverage::UiaEventRecord>& records)
        {
            for (auto automationId : { L"ChildNew1", L"ExtraA", L"ExtraB", L"ExtraC" })
            {
                if (!UiaCoverage::HasStructureChange(records, StructureChangeType_ChildAdded, automationId))
                {
                    return false;
                }
            }
            return true;
        }, timeout);
        LogStructureChanges(handler);
        VERIFY_IS_TRUE(addedReceived);
        handler->Clear();

        LOG_OUTPUT(L"One turn removes the new parent's child and the child just added to ParentB: both parents report ChildRemoved.");
        RunOnUIThread([&]()
        {
            panelNew->Children->RemoveAt(0);
            panelB->Children->RemoveAt(1);
        });
        TestServices::WindowHelper->WaitForIdle();
        const bool removedReceived = handler->WaitFor([](const std::vector<UiaCoverage::UiaEventRecord>& records)
        {
            return UiaCoverage::HasStructureChange(records, StructureChangeType_ChildRemoved, L"ParentNew") &&
                UiaCoverage::HasStructureChange(records, StructureChangeType_ChildRemoved, L"ParentB");
        }, timeout);
        LogStructureChanges(handler);
        VERIFY_IS_TRUE(removedReceived);
    }

} } } } } }
