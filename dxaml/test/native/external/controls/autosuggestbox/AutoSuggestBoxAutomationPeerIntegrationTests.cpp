// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "AutoSuggestBoxAutomationPeerIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>

#include <AutomationClient\AutomationGenericTests.h>
#include <AutomationClient\AutomationEventHandler.h>
#include <AutomationClient\AutomationClientManager.h>
#include <Patterns\InvokePatternHandler.h>

#include <Collection.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace AutoSuggestBox {

    namespace
    {
        // Listens to the text box inside the AutoSuggestBox like a screen reader, and sets the event when it is told the
        // expected name.
        class TextBoxNameChangedHandler : public AutomationClient::AutomationPropertyChangedHandler<1>
        {
        public:
            TextBoxNameChangedHandler(std::shared_ptr<Event> toldEvent, Platform::String^ expectedName)
                : AutomationPropertyChangedHandler(
                    AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromClassName(L"TextBox"),
                    toldEvent,
                    TreeScope_Element,
                    std::array<PROPERTYID, 1>{ UIA_NamePropertyId })
                , m_expectedName(expectedName->Data())
            {
            }

            HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(
                __RPC__in_opt IUIAutomationElement* sender,
                PROPERTYID propertyId,
                VARIANT newValue) override
            {
                if (newValue.vt == VT_BSTR && newValue.bstrVal && m_expectedName == newValue.bstrVal)
                {
                    return AutomationPropertyChangedHandler::HandlePropertyChangedEvent(sender, propertyId, newValue);
                }
                return S_OK;
            }

        private:
            std::wstring m_expectedName;
        };

        // Verifies that a screen reader is told the expected name of the text box after a change. The change runs on the UI
        // thread, but this function must not, because UI Automation can need that thread while the function waits.
        void VerifyTextBoxNameIsTold(Platform::String^ expectedName, const std::function<void()>& change)
        {
            auto toldEvent = std::make_shared<Event>();
            wrl::ComPtr<TextBoxNameChangedHandler> handler;

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                handler.Attach(new TextBoxNameChangedHandler(toldEvent, expectedName));
                handler->AttachEventHandler();
            });

            // UI Automation can tell XAML about the new listener a little later.
            bool isListening = false;
            for (int i = 0; i < 100 && !isListening; ++i)
            {
                TestServices::WindowHelper->SynchronouslyTickUIThread(1);
                RunOnUIThread([&]()
                {
                    isListening = xaml_automation_peers::AutomationPeer::ListenerExists(xaml_automation_peers::AutomationEvents::PropertyChanged);
                });
            }

            RunOnUIThread(change);
            const bool isTold = toldEvent->WaitForNoThrow();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (handler)
                {
                    handler->RemoveEventHandler();
                }
            });

            VERIFY_IS_TRUE(isListening);
            VERIFY_IS_TRUE(isTold);
        }

        // The functions below must be called on the UI thread.

        // Verifies the name that a screen reader gets for the text box inside the AutoSuggestBox.
        void VerifyTextBoxName(xaml_controls::AutoSuggestBox^ autoSuggestBox, Platform::String^ expectedName)
        {
            auto textBox = TreeHelper::GetVisualChildByType<xaml_controls::TextBox>(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);

            auto textBoxPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBox);
            VERIFY_IS_NOT_NULL(textBoxPeer);
            VERIFY_ARE_EQUAL(expectedName, textBoxPeer->GetName());
        }

        // Loads an AutoSuggestBox that has a template of an app's own.
        xaml_controls::AutoSuggestBox^ LoadWithOwnTemplate(const std::wstring& templateContent)
        {
            const std::wstring markup =
                LR"(<AutoSuggestBox xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <AutoSuggestBox.Template>
                            <ControlTemplate TargetType="AutoSuggestBox">)" + templateContent + LR"(</ControlTemplate>
                        </AutoSuggestBox.Template>
                    </AutoSuggestBox>)";

            return safe_cast<xaml_controls::AutoSuggestBox^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        }
    }

    bool AutoSuggestBoxAutomationPeerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool AutoSuggestBoxAutomationPeerIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool AutoSuggestBoxAutomationPeerIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyControlledPeersPropertyChangedEvent()
    {
        TestCleanupWrapper cleanup;

        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> spAutomationPropertyChangedEventHandler;
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestAutoSuggestBox";
        uiaInfo.m_AutomationID = L"TestAutoSuggestBox";
        uiaInfo.m_ItemStatus = L"TestAutoSuggestBox";
        uiaInfo.m_cType = UIA_GroupControlTypeId;

        auto autoSuggestBox = SetupTest(
            ref new Platform::String(uiaInfo.m_Name),
            nullptr /* AutomationName */,
            nullptr /* AutomationId */,
            nullptr /* AccessKey */);

        RunOnUIThread([&]()
        {
            auto automationPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(autoSuggestBox);
        });

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto controllerForUIAPropertyChangedEvent = std::make_shared<Event>();
            const std::array<PROPERTYID, 1> saPropertyIds = { UIA_ControllerForPropertyId };
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationPropertyChangedEventHandler.Attach(new AutomationClient::AutomationPropertyChangedHandler<1>(spAutomationClientManager, controllerForUIAPropertyChangedEvent, TreeScope_Subtree, saPropertyIds));
            spAutomationPropertyChangedEventHandler->AttachEventHandler();
        });

        RunOnUIThread([&]()
        {
            // As soon as handler gets called for any of the above three properties, success and bail.
            autoSuggestBox->IsSuggestionListOpen = true;
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            // As soon as handler gets called for any of the above three properties, success and bail.
            spAutomationPropertyChangedEventHandler->ConfirmAndUnregister();
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyAutomationProperties()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> spAutomationPropertyChangedEventHandler;
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestAutoSuggestBox";
        uiaInfo.m_AutomationID = L"TestAutoSuggestBox";
        uiaInfo.m_ItemStatus = L"TestAutoSuggestBox";
        uiaInfo.m_cType = UIA_GroupControlTypeId;
        const WCHAR* accessKeyMessage = L"Alt, A";

        auto autoSuggestBox = SetupTest(
            ref new Platform::String(uiaInfo.m_Name),
            ref new Platform::String(uiaInfo.m_Name),
            ref new Platform::String(uiaInfo.m_AutomationID),
            L"A");

        RunOnUIThread([&]()
        {
            auto textBox = TreeHelper::GetVisualChildByType<xaml_controls::TextBox>(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);

            VERIFY_ARE_EQUAL(
                ref new Platform::String(L""),
                xaml_automation::AutomationProperties::GetAccessKey(textBox));
            VERIFY_ARE_EQUAL(
                ref new Platform::String(L""),
                xaml_automation::AutomationProperties::GetAutomationId(textBox));
        });

        // Verify the automation properties are set for the auto suggest box
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
            wrl::ComPtr<IUIAutomationElement> spUITextBoxAutomationElement;
            wrl::ComPtr<IUIAutomationCondition> spUIAutomationTrueCondition;
            wrl::ComPtr<IUIAutomationTreeWalker> spUIAutomationTreeWalker;
            wrl::ComPtr<IUIAutomation> spUIAutomation;
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

            LOG_OUTPUT(L"Verifying UIA Client side node for AutoSuggestBox exist.");
            VERIFY_IS_NOT_NULL(spUIAutomationElement);

            Common::AutoVariant autoVar;

            LOG_OUTPUT(L"Verifying UIA Name property from Client side node for AutoSuggestBox.");
            spUIAutomationElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(uiaInfo.m_Name, (autoVar.Storage())->bstrVal));

            LOG_OUTPUT(L"Verifying UIA AutomationId property from Client side node for AutoSuggestBox.");
            spUIAutomationElement->GetCurrentPropertyValue(UIA_AutomationIdPropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(uiaInfo.m_AutomationID, (autoVar.Storage())->bstrVal));

            LOG_OUTPUT(L"Verifying UIA ControlType property from Client side node for AutoSuggestBox.");
            spUIAutomationElement->GetCurrentPropertyValue(UIA_ControlTypePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(uiaInfo.m_cType == ((autoVar.Storage())->lVal));

            // The text box should also have the same UIA Name as the AutoSuggestBox. The text box is the first child of the group.
            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTrueCondition(&spUIAutomationTrueCondition), L"ListBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed in creating True PropertyCondition.");
            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTreeWalker(spUIAutomationTrueCondition.Get(), &spUIAutomationTreeWalker), L"ListBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed in creating TreeWalker.");

            LOG_OUTPUT(L"Navigate to the Text Box in AutoSuggestBox.");
            spUIAutomationTreeWalker->GetFirstChildElement(spUIAutomationElement.Get(), &spUITextBoxAutomationElement);
            VERIFY_IS_NOT_NULL(spUITextBoxAutomationElement);

            LOG_OUTPUT(L"Verifying UIA Name property from text box for AutoSuggestBox.");
            spUITextBoxAutomationElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(uiaInfo.m_Name, (autoVar.Storage())->bstrVal));

            LOG_OUTPUT(L"Verifying UIA AccessKey property from text box for AutoSuggestBox.");
            spUITextBoxAutomationElement->GetCurrentPropertyValue(UIA_AccessKeyPropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(accessKeyMessage, (autoVar.Storage())->bstrVal));
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyTextBoxAccessKeyPrecedence()
    {
        TestCleanupWrapper cleanup;

        auto autoSuggestBox = SetupTest(
            L"TestAutoSuggestBox",
            nullptr /* AutomationName */,
            nullptr /* AutomationId */,
            L"A");

        RunOnUIThread([&]()
        {
            auto altA = ref new Platform::String(L"Alt, A");
            auto altB = ref new Platform::String(L"Alt, B");
            auto altX = ref new Platform::String(L"Alt, X");
            auto scopedAltMA = ref new Platform::String(L"Alt, M, A");
            auto scopedAltSA = ref new Platform::String(L"Alt, S, A");
            auto parentShortcut = ref new Platform::String(L"Ctrl+K");
            auto childShortcut = ref new Platform::String(L"Child shortcut");
            auto emptyAccessKey = ref new Platform::String(L"");

            auto textBox = TreeHelper::GetVisualChildByType<xaml_controls::TextBox>(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);

            auto textBoxPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBox);
            VERIFY_IS_NOT_NULL(textBoxPeer);

            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());
            VERIFY_ARE_EQUAL(emptyAccessKey, xaml_automation::AutomationProperties::GetAccessKey(textBox));

            autoSuggestBox->AccessKey = L"B";
            VERIFY_ARE_EQUAL(altB, textBoxPeer->GetAccessKey());

            xaml_automation::AutomationProperties::SetAccessKey(autoSuggestBox, parentShortcut);
            VERIFY_ARE_EQUAL(parentShortcut, textBoxPeer->GetAccessKey());

            xaml_automation::AutomationProperties::SetAccessKey(autoSuggestBox, emptyAccessKey);
            VERIFY_ARE_EQUAL(emptyAccessKey, textBoxPeer->GetAccessKey());

            autoSuggestBox->ClearValue(xaml_automation::AutomationProperties::AccessKeyProperty);
            autoSuggestBox->AccessKey = L"A";
            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());

            auto scopeOwner = ref new xaml_controls::Button();
            scopeOwner->IsAccessKeyScope = true;
            scopeOwner->AccessKey = L"M";
            autoSuggestBox->AccessKeyScopeOwner = scopeOwner;
            VERIFY_ARE_EQUAL(scopedAltMA, textBoxPeer->GetAccessKey());

            scopeOwner->AccessKey = L"S";
            VERIFY_ARE_EQUAL(scopedAltSA, textBoxPeer->GetAccessKey());

            autoSuggestBox->AccessKeyScopeOwner = nullptr;
            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());

            textBox->AccessKey = L"X";
            VERIFY_ARE_EQUAL(altX, textBoxPeer->GetAccessKey());

            textBox->AccessKey = L"";
            VERIFY_ARE_EQUAL(emptyAccessKey, textBoxPeer->GetAccessKey());

            textBox->ClearValue(xaml::UIElement::AccessKeyProperty);
            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());

            xaml_automation::AutomationProperties::SetAccessKey(textBox, childShortcut);
            VERIFY_ARE_EQUAL(childShortcut, xaml_automation::AutomationProperties::GetAccessKey(textBox));
            VERIFY_ARE_EQUAL(childShortcut, textBoxPeer->GetAccessKey());

            xaml_automation::AutomationProperties::SetAccessKey(textBox, emptyAccessKey);
            VERIFY_ARE_EQUAL(emptyAccessKey, xaml_automation::AutomationProperties::GetAccessKey(textBox));
            VERIFY_ARE_EQUAL(emptyAccessKey, textBoxPeer->GetAccessKey());

            textBox->ClearValue(xaml_automation::AutomationProperties::AccessKeyProperty);
            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());

            auto standaloneTextBox = ref new xaml_controls::TextBox();
            standaloneTextBox->AccessKey = L"Q";
            auto standaloneTextBoxPeer =
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(standaloneTextBox);
            VERIFY_IS_NOT_NULL(standaloneTextBoxPeer);
            VERIFY_ARE_EQUAL(
                emptyAccessKey,
                xaml_automation::AutomationProperties::GetAccessKey(standaloneTextBox));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Alt, Q"), standaloneTextBoxPeer->GetAccessKey());
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyTextBoxAccessKeyScopeCycleDoesNotRecurse()
    {
        TestCleanupWrapper cleanup;

        auto autoSuggestBox = SetupTest(
            L"TestAutoSuggestBox",
            nullptr /* AutomationName */,
            nullptr /* AutomationId */,
            L"A");

        RunOnUIThread([&]()
        {
            auto altA = ref new Platform::String(L"Alt, A");

            auto textBox = TreeHelper::GetVisualChildByType<xaml_controls::TextBox>(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);

            auto textBoxPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBox);
            VERIFY_IS_NOT_NULL(textBoxPeer);

            // Baseline: the parent's access key propagates to the editable TextBox.
            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());

            // Create a cycle: make the AutoSuggestBox's access-key scope owner the very
            // TextBox whose peer forwards its access key back to the AutoSuggestBox peer.
            // Without a reentrancy guard, resolving the access key recurses until the
            // stack overflows.
            textBox->IsAccessKeyScope = true;
            autoSuggestBox->AccessKeyScopeOwner = textBox;

            // The query must return rather than recurse indefinitely. Reaching the next
            // line at all is the core assertion. Querying twice confirms the guard is
            // reset after each call and does not leave the peer in a dirty state.
            auto firstResult = textBoxPeer->GetAccessKey();
            VERIFY_IS_NOT_NULL(firstResult);
            auto secondResult = textBoxPeer->GetAccessKey();
            VERIFY_ARE_EQUAL(firstResult, secondResult);

            // Breaking the cycle must restore normal parent propagation, proving the
            // reentrancy guard was correctly cleared after each query.
            autoSuggestBox->AccessKeyScopeOwner = nullptr;
            textBox->IsAccessKeyScope = false;
            VERIFY_ARE_EQUAL(altA, textBoxPeer->GetAccessKey());
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyAccessKeyNotForwardedToNonAutoSuggestBoxTextBox()
    {
        TestCleanupWrapper cleanup;

        // The forwarding logic lives in the shared TextBoxAutomationPeer, which every
        // TextBox uses - including the editable TextBox inside a ComboBox. Verify that a
        // TextBox whose templated parent is not an AutoSuggestBox never inherits the
        // parent's access key, so the behavior stays scoped to AutoSuggestBox.
        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->IsEditable = true;
            comboBox->AccessKey = L"A";
            comboBox->Items->Append(ref new Platform::String(L"Item 1"));
            comboBox->Items->Append(ref new Platform::String(L"Item 2"));

            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto emptyAccessKey = ref new Platform::String(L"");

            auto textBox = TreeHelper::GetVisualChildByType<xaml_controls::TextBox>(comboBox);
            VERIFY_IS_NOT_NULL(textBox);

            auto textBoxPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBox);
            VERIFY_IS_NOT_NULL(textBoxPeer);

            // The ComboBox's access key must not leak into its editable TextBox peer:
            // the shared peer only forwards for an AutoSuggestBox's own template part.
            VERIFY_ARE_EQUAL(emptyAccessKey, xaml_automation::AutomationProperties::GetAccessKey(textBox));
            VERIFY_ARE_EQUAL(emptyAccessKey, textBoxPeer->GetAccessKey());
        });
    }


    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyDefaultAutomationName()
    {
        TestCleanupWrapper cleanup;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestAutoSuggestBox";
        uiaInfo.m_cType = UIA_GroupControlTypeId;

        auto autoSuggestBox = SetupTest(
            ref new Platform::String(uiaInfo.m_Name),
            nullptr /* AutomationName */,
            nullptr /* AutomationId */,
            nullptr /* AccessKey */);

        // Verify the automation properties are set for the auto suggest box
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
            wrl::ComPtr<IUIAutomationElement> spUITextBoxAutomationElement;
            wrl::ComPtr<IUIAutomationCondition> spUIAutomationTrueCondition;
            wrl::ComPtr<IUIAutomationTreeWalker> spUIAutomationTreeWalker;
            wrl::ComPtr<IUIAutomation> spUIAutomation;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

            // The text box should also have the same UIA Name as the AutoSuggestBox. The text box is the first child of the group.
            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTrueCondition(&spUIAutomationTrueCondition), L"ListBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed in creating True PropertyCondition.");
            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTreeWalker(spUIAutomationTrueCondition.Get(), &spUIAutomationTreeWalker), L"ListBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed in creating TreeWalker.");

            LOG_OUTPUT(L"Verifying UIA Client side node for AutoSuggestBox exist.");
            VERIFY_IS_NOT_NULL(spUIAutomationElement);

            Common::AutoVariant autoVar;

            LOG_OUTPUT(L"Verifying UIA Name property from Client side node for TextBox above AutoSuggestBox.");
            spUIAutomationElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(uiaInfo.m_Name, (autoVar.Storage())->bstrVal));

            LOG_OUTPUT(L"Verifying UIA ControlType property from Client side node for AutoSuggestBox.");
            spUIAutomationElement->GetCurrentPropertyValue(UIA_ControlTypePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(uiaInfo.m_cType == ((autoVar.Storage())->lVal));

            LOG_OUTPUT(L"Navigate to the Text Box in AutoSuggestBox.");
            spUIAutomationTreeWalker->GetFirstChildElement(spUIAutomationElement.Get(), &spUITextBoxAutomationElement);
            VERIFY_IS_NOT_NULL(spUITextBoxAutomationElement);

            LOG_OUTPUT(L"Verifying UIA Name property from text box for AutoSuggestBox.");
            spUITextBoxAutomationElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(uiaInfo.m_Name, (autoVar.Storage())->bstrVal));
        });

        TestServices::WindowHelper->WaitForIdle();
    }


    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyTextBoxNameFollowsAutomationName()
    {
        TestCleanupWrapper cleanup;

        auto autoSuggestBox = SetupTest(
            L"Header",
            L"Street",
            nullptr /* AutomationId */,
            nullptr /* AccessKey */);

        RunOnUIThread([&]()
        {
            VerifyTextBoxName(autoSuggestBox, L"Street");

            LOG_OUTPUT(L"The name changes while the AutoSuggestBox is shown, for example because the user chose another language.");
            xaml_automation::AutomationProperties::SetName(autoSuggestBox, L"Road");
            VerifyTextBoxName(autoSuggestBox, L"Road");

            LOG_OUTPUT(L"Without a name, the header names the text box, or else the placeholder.");
            xaml_automation::AutomationProperties::SetName(autoSuggestBox, L"");
            VerifyTextBoxName(autoSuggestBox, L"Header");

            autoSuggestBox->Header = nullptr;
            autoSuggestBox->PlaceholderText = L"Type here";
            VerifyTextBoxName(autoSuggestBox, L"Type here");

            LOG_OUTPUT(L"The AutoSuggestBox can get a name again, and lose it again.");
            xaml_automation::AutomationProperties::SetName(autoSuggestBox, L"Lane");
            VerifyTextBoxName(autoSuggestBox, L"Lane");

            autoSuggestBox->ClearValue(xaml_automation::AutomationProperties::NameProperty);
            VerifyTextBoxName(autoSuggestBox, L"Type here");
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyTextBoxNameFollowsLateAutomationName()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::AutoSuggestBox^ autoSuggestBox = nullptr;

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <AutoSuggestBox x:Name="autoSuggestBox" PlaceholderText="Type here" AutomationProperties.Name="{Binding}" />
                    </StackPanel>)"));
            autoSuggestBox = safe_cast<xaml_controls::AutoSuggestBox^>(root->FindName(L"autoSuggestBox"));

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The data of the binding comes after the template was applied.");
            VerifyTextBoxName(autoSuggestBox, L"Type here");

            root->DataContext = L"Street";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyTextBoxName(autoSuggestBox, L"Street");
        });

        RunOnUIThread([&]()
        {
            root->Children->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The name changes while the AutoSuggestBox is unloaded.");
            xaml_automation::AutomationProperties::SetName(autoSuggestBox, L"Road");

            root->Children->Append(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyTextBoxName(autoSuggestBox, L"Road");
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyTextBoxNamePropertyChangedEvent()
    {
        TestCleanupWrapper cleanup;

        auto autoSuggestBox = SetupTest(
            nullptr /* HeaderText */,
            L"Street",
            nullptr /* AutomationId */,
            nullptr /* AccessKey */);

        LOG_OUTPUT(L"Only the name changes. That causes no layout, after which XAML would look for changed names itself.");
        VerifyTextBoxNameIsTold(L"Road", [&]()
        {
            xaml_automation::AutomationProperties::SetName(autoSuggestBox, L"Road");
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::VerifyTextBoxKeepsItsOwnAutomationName()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::AutoSuggestBox^ withNamedTextBox = nullptr;
        xaml_controls::AutoSuggestBox^ withBoundTextBox = nullptr;
        xaml_controls::AutoSuggestBox^ withTwoTextBoxes = nullptr;

        RunOnUIThread([&]()
        {
            withNamedTextBox = LoadWithOwnTemplate(LR"(<TextBox x:Name="TextBox" AutomationProperties.Name="Own name" />)");
            withBoundTextBox = LoadWithOwnTemplate(LR"(<TextBox x:Name="TextBox" AutomationProperties.Name="{Binding}" />)");
            withTwoTextBoxes = LoadWithOwnTemplate(
                LR"(<StackPanel>
                        <TextBox x:Name="TextBox" />
                        <TextBox x:Name="OtherTextBox" PlaceholderText="Other" />
                    </StackPanel>)");

            xaml_automation::AutomationProperties::SetName(withNamedTextBox, L"Street");
            xaml_automation::AutomationProperties::SetName(withBoundTextBox, L"Street");
            xaml_automation::AutomationProperties::SetName(withTwoTextBoxes, L"Street");

            root = ref new xaml_controls::StackPanel();
            root->Children->Append(withNamedTextBox);
            root->Children->Append(withBoundTextBox);
            root->Children->Append(withTwoTextBoxes);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A name from an app's own template stays.");
            VerifyTextBoxName(withNamedTextBox, L"Own name");

            LOG_OUTPUT(L"Without one, the text box follows in such a template as well. Another text box in it does not.");
            xaml_automation::AutomationProperties::SetName(withTwoTextBoxes, L"Road");
            VerifyTextBoxName(withTwoTextBoxes, L"Road");

            auto otherTextBox = TreeHelper::GetVisualChildByName(withTwoTextBoxes, L"OtherTextBox");
            VERIFY_IS_NOT_NULL(otherTextBox);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Other"), xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(otherTextBox)->GetName());

            LOG_OUTPUT(L"A name that the app gives the text box later stays too, even if both had the same name at first.");
            auto textBox = TreeHelper::GetVisualChildByType<xaml_controls::TextBox>(withTwoTextBoxes);
            xaml_automation::AutomationProperties::SetName(textBox, L"Road");
            xaml_automation::AutomationProperties::SetName(withTwoTextBoxes, L"Lane");
            VerifyTextBoxName(withTwoTextBoxes, L"Road");

            LOG_OUTPUT(L"When the app takes it away again, the text box has the name of its AutoSuggestBox.");
            textBox->ClearValue(xaml_automation::AutomationProperties::NameProperty);
            VerifyTextBoxName(withTwoTextBoxes, L"Lane");

            LOG_OUTPUT(L"A binding from the template stays, and names the text box as soon as it has data.");
            VerifyTextBoxName(withBoundTextBox, L"Street");
            root->DataContext = L"Own data";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyTextBoxName(withBoundTextBox, L"Own data");
        });
    }

    void AutoSuggestBoxAutomationPeerIntegrationTests::CanUseInvokePatternToSubmitQuery()
    {
        TestCleanupWrapper cleanup;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestAutoSuggestBox";
        uiaInfo.m_cType = UIA_GroupControlTypeId;

        auto autoSuggestBox = SetupTest(
            ref new Platform::String(uiaInfo.m_Name),
            nullptr /* AutomationName */,
            nullptr /* AutomationId */,
            nullptr /* AccessKey */);

        Event querySubmittedEvent;
        auto querySubmittedRegistration = CreateSafeEventRegistration(xaml_controls::AutoSuggestBox, QuerySubmitted);
        querySubmittedRegistration.Attach(autoSuggestBox, [&]() { querySubmittedEvent.Set(); });

        // Verify the automation properties are set for the auto suggest box
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            wrl::ComPtr<IUIAutomationElement> automationElement;
            automationClientManager->GetCurrentUIAutomationElement(&automationElement);

            wrl::ComPtr<IUIAutomationInvokePattern> invokePattern;
            LogThrow_IfFailed(automationElement->GetCurrentPatternAs(UIA_InvokePatternId, __uuidof(IUIAutomationInvokePattern), &invokePattern));
            LogThrow_IfFailed(invokePattern->Invoke());
        });

        LOG_OUTPUT(L"Wait for the QuerySubmitted event to fire after invoking it using the UIA's Invoke pattern.");
        querySubmittedEvent.WaitForDefault();
    }

    xaml_controls::AutoSuggestBox^ AutoSuggestBoxAutomationPeerIntegrationTests::SetupTest(
        Platform::String^ headerText,
        Platform::String^ automationName,
        Platform::String^ automationId,
        Platform::String^ accessKey)
    {
        xaml_controls::AutoSuggestBox^ autoSuggestBox = nullptr;

        RunOnUIThread([&]()
        {
            auto itemList = ref new Platform::Collections::Vector<Platform::String^>();

            itemList->Append("Red");
            itemList->Append("Blue");
            itemList->Append("Yellow");

            autoSuggestBox = ref new xaml_controls::AutoSuggestBox();
            autoSuggestBox->ItemsSource = itemList;
            autoSuggestBox->Header = headerText;

            if (automationName != nullptr)
            {
                xaml_automation::AutomationProperties::SetName(autoSuggestBox, automationName);
            }

            if (automationId)
            {
                xaml_automation::AutomationProperties::SetAutomationId(autoSuggestBox, automationId);
            }

            if (accessKey)
            {
                autoSuggestBox->AccessKey = accessKey;
            }

            TestServices::WindowHelper->WindowContent = autoSuggestBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        return autoSuggestBox;
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::AutoSuggestBox
