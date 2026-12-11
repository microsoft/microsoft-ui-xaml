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
            
            auto structureChangeEvent = std::make_shared<Event>();
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationStructureChangeHandler.Attach(new AutomationClient::AutomationStructureChangeHandler(spAutomationClientManager, structureChangeEvent, TreeScope_Subtree));

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildAdded");
            spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildAdded);
            spAutomationStructureChangeHandler->AttachEventHandler();
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildAdded, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildRemoved");
            spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildRemoved);
            spAutomationStructureChangeHandler->AttachEventHandler();

            xaml_automation_peers::AutomationPeer^ childButtonAP;
            RunOnUIThread([&]()
            {
                childButtonAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(static_cast<xaml_controls::Button^>(button->Content));
                button->Content = nullptr;
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildRemoved, childButtonAP);
            });
            
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernInvalidated");
            spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenInvalidated);
            spAutomationStructureChangeHandler->AttachEventHandler();
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenInvalidated, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernBulkAdded");
            spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenBulkAdded);
            spAutomationStructureChangeHandler->AttachEventHandler();
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenBulkAdded, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernBulkRemoved");
            spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenBulkRemoved);
            spAutomationStructureChangeHandler->AttachEventHandler();
            RunOnUIThread([&]()
            {
                buttonAP->RaiseStructureChangedEvent(xaml_automation_peers::AutomationStructureChangeType::ChildrenBulkRemoved, nullptr);
            });
            spAutomationStructureChangeHandler->ConfirmAndUnregister();

            WEX::Logging::Log::Comment(L"Add Event Handler on UI thread and Raise Structure Change event for ChildernReordered");
            spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenReordered);
            spAutomationStructureChangeHandler->AttachEventHandler();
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

        xaml_controls::StackPanel^ stackPanel1;
        xaml_controls::StackPanel^ stackPanel2;
        wrl::ComPtr<AutomationClient::AutomationStructureChangeHandler> spAutomationStructureChangeHandler;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestStructureChangeEvents";
        uiaInfo.m_AutomationID = L"TestStructureChangeEvents";
        uiaInfo.m_cType = UIA_ButtonControlTypeId;

        RunOnUIThread([&]()
        {
            xaml_automation_peers::AutomationPeer^ automationPeer;
            xaml_controls::Button^ uiAutomationElement = ref new xaml_controls::Button();
            xaml_controls::Button^ subTree1 = ref new xaml_controls::Button();
            xaml_controls::Button^ subTree2 = ref new xaml_controls::Button();
            xaml_controls::StackPanel^ body = ref new xaml_controls::StackPanel();
            stackPanel1 = ref new xaml_controls::StackPanel();
            stackPanel2 = ref new xaml_controls::StackPanel();

            xaml_automation::AutomationProperties::SetName(uiAutomationElement, ref new Platform::String(uiaInfo.m_Name));
            automationPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(uiAutomationElement);

            subTree1->Content = stackPanel1;
            subTree2->Content = stackPanel2;
            body->Orientation = xaml_controls::Orientation::Horizontal;
            body->Children->Append(subTree1);
            body->Children->Append(subTree2);
            uiAutomationElement->Content = body;
            TestServices::WindowHelper->WindowContent = uiAutomationElement;
            TestServices::Utilities->SetMockUIAClientsListening();
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto structureChangeEvent = std::make_shared<Event>();
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationStructureChangeHandler.Attach(new AutomationClient::AutomationStructureChangeHandler(spAutomationClientManager, structureChangeEvent, TreeScope_Subtree));
        });

        WEX::Logging::Log::Comment(L"Verifying ChildAdded when entering.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildAdded);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved when toggling Visibility.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildRemoved);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Visibility = xaml::Visibility::Collapsed;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded when toggling Visibility.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildAdded);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Visibility = xaml::Visibility::Visible;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded when reparenting.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildAdded);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                auto child = stackPanel1->Children->GetAt(0);
                stackPanel1->Children->RemoveAt(0);
                stackPanel2->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved when reparenting.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildRemoved);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                auto child = stackPanel2->Children->GetAt(0);
                stackPanel2->Children->RemoveAt(0);
                stackPanel1->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded does not fire when toggling Visibility twice during the same tick.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildAdded);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Visibility = xaml::Visibility::Collapsed;
                stackPanel1->Visibility = xaml::Visibility::Visible;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved does not fire when toggling Visibility twice during the same tick.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildRemoved);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Visibility = xaml::Visibility::Collapsed;
                stackPanel1->Visibility = xaml::Visibility::Visible;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved when leaving.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildRemoved);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                stackPanel1->Children->Clear();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildAdded does not fire when entering and leaving during the same tick.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildAdded);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Children->Append(child);
                stackPanel1->Children->Clear();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildRemoved does not fire when entering and leaving during the same tick.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildRemoved);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                child->Text = "hello";
                stackPanel1->Children->Append(child);
                stackPanel1->Children->Clear();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmNegativeAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildBulkAdded.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenBulkAdded);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                for (int i = 0; i < 25; i++)
                {
                    xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                    child->Text = "hello";
                    stackPanel1->Children->Append(child);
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
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenBulkRemoved);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                stackPanel1->Children->Clear();
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->ConfirmAndUnregister();
            });
        }

        WEX::Logging::Log::Comment(L"Verifying ChildrenInvalidated.");
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spAutomationStructureChangeHandler->Init(StructureChangeType::StructureChangeType_ChildrenInvalidated);
                spAutomationStructureChangeHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                for (int i = 0; i < 15; i++)
                {
                    xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                    child->Text = "hello";
                    stackPanel1->Children->Append(child);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                stackPanel1->Children->Clear();

                for (int i = 0; i < 15; i++)
                {
                    xaml_controls::TextBlock^ child = ref new xaml_controls::TextBlock();
                    child->Text = "hello";
                    stackPanel1->Children->Append(child);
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
        wrl::ComPtr<IUIAutomation> automation;
        auto handler = UiaCoverage::RecordingUiaEventHandler::Create();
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
                panelA = nullptr;
                panelB = nullptr;
                childA1 = nullptr;
                childA2 = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto makeButton = [](const wchar_t* automationId)
            {
                auto button = ref new xaml_controls::Button();
                button->Width = 100;
                button->Height = 30;
                xaml_automation::AutomationProperties::SetAutomationId(button, ref new Platform::String(automationId));
                return button;
            };

            auto root = ref new xaml_controls::StackPanel();

            auto parentA = makeButton(L"ParentA");
            panelA = ref new xaml_controls::StackPanel();
            childA1 = makeButton(L"ChildA1");
            childA2 = makeButton(L"ChildA2");
            panelA->Children->Append(childA1);
            panelA->Children->Append(childA2);
            parentA->Content = panelA;
            parentA->Width = 200;
            parentA->Height = 120;
            root->Children->Append(parentA);

            auto parentB = makeButton(L"ParentB");
            panelB = ref new xaml_controls::StackPanel();
            panelB->Children->Append(makeButton(L"ChildB1"));
            panelB->Children->Append(makeButton(L"ChildB2"));
            parentB->Content = panelB;
            parentB->Width = 200;
            parentB->Height = 120;
            root->Children->Append(parentB);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            Platform::Object^ uiaWindow = nullptr;
            TestServices::WindowHelper->GetUIAWindow(&uiaWindow);
            TestServices::Utilities->SetMockUIAClientsListening();
        });

        LOG_OUTPUT(L"A UIA client walks to every element, which creates the peers and records their parents, then listens for StructureChanged events.");
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = UiaCoverage::CreateUiaClient();
            auto host = UiaCoverage::GetHostElement(automation.Get());
            for (auto automationId : { L"ParentA", L"ChildA1", L"ChildA2", L"ParentB", L"ChildB1", L"ChildB2" })
            {
                VERIFY_IS_NOT_NULL(UiaCoverage::FindByAutomationId(automation.Get(), host.Get(), automationId).Get());
            }

            auto cacheRequest = UiaCoverage::CreateAutomationIdCacheRequest(automation.Get());
            VERIFY_SUCCEEDED(automation->AddStructureChangedEventHandler(host.Get(), TreeScope_Subtree, cacheRequest.Get(), handler.Get()));
        });
        TestServices::WindowHelper->WaitForIdle();
        handler->Clear();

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

} } } } } }
