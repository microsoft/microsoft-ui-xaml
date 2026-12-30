// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ComboBoxAutomationIntegrationTests.h"
#include <AutomationClient\AutomationClientManager.h>
#include <collection.h>

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>

#include <CustomPropertySupport.h>
#include <ComboBoxHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    ref class PersonObject sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
    public:
        PersonObject(Platform::String^ firstName, Platform::String^ lastName)
        {
            this->FirstName = firstName;
            this->LastName = lastName;
        }

        Platform::String^ GetStringRepresentation() override
        {
            return FirstName + LastName;
        }

    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"FirstName", Platform::String::typeid,
                MAKEPROPGET(PersonObject^, FirstName),
                MAKEPROPSET(PersonObject^, FirstName, Platform::String^)
                );

            AddCustomProperty(L"LastName", Platform::String::typeid,
                MAKEPROPGET(PersonObject^, LastName),
                MAKEPROPSET(PersonObject^, LastName, Platform::String^)
                );
        }

    public:
        property Platform::String^ FirstName;
        property Platform::String^ LastName;
    };


    bool ComboBoxAutomationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }
     
    bool ComboBoxAutomationIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ComboBoxAutomationIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ComboBoxAutomationIntegrationTests::ValidateSizeOfPropertiesForFaceplate()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, Loaded);

        xaml_controls::ComboBox^ comboBox = nullptr;
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestComboBoxName";
        uiaInfo.m_AutomationID = L"TestComboBoxId";
        uiaInfo.m_ItemStatus = L"TestComboBox";
        uiaInfo.m_cType = UIA_PaneControlTypeId;

        RunOnUIThread([&]()
        {
            auto rootPanel = dynamic_cast<xaml_controls::Grid^> (xaml_markup::XamlReader::Load(
                L"<Grid x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"  <ComboBox x:Name='comboBox' Background='RoyalBlue' SelectedIndex='1'  Width='350' AutomationProperties.Name='TestComboBoxName'> "
                L"    <TextBlock Text='item one' />"
                L"    <TextBlock Text='item two' />"
                L"    <TextBlock Text='item three' />"
                L"  </ComboBox>"
                L"</Grid>"));

            comboBox = dynamic_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"comboBox"));
            VERIFY_IS_NOT_NULL(comboBox);

            loadedRegistration.Attach(comboBox, [loadedEvent]()
            {
                LOG_OUTPUT(L"ComboBox.Loaded event raised.");
                loadedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        LOG_OUTPUT(L"Waiting for ComboBox.Loaded event...");
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
            wrl::ComPtr<IUIAutomationSelectionPattern> spUIAutomationSelectionPattern;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

            LOG_OUTPUT(L"Verifying UIA Client side node for ComboBox exists.");
            VERIFY_IS_NOT_NULL(spUIAutomationElement);

            LogThrow_IfFailedWithMessage(spUIAutomationElement->GetCurrentPatternAs(UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern), &spUIAutomationSelectionPattern),
                 L"ComboBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed getting Selection Pattern.");

            wrl::ComPtr<IUIAutomationElementArray> spCurrentUIASelection;
            LogThrow_IfFailedWithMessage(spUIAutomationSelectionPattern->GetCurrentSelection(&spCurrentUIASelection), L"ComboBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed while getting selected Items.");

            int count = 0;
            LogThrow_IfFailedWithMessage(spCurrentUIASelection->get_Length(&count), L"ComboBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed while getting selected count.");
            LOG_OUTPUT(L"Verifying that selected count is 1.");
            VERIFY_IS_TRUE(count == 1);

            Common::AutoVariant autoVar;
            wrl::ComPtr<IUIAutomationElement> spSelectedUIAutomationElement;
            LOG_OUTPUT(L"Get the selected element in ComboBox");
            LogThrow_IfFailedWithMessage(spCurrentUIASelection->GetElement(0, &spSelectedUIAutomationElement), L"ComboBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed while getting selected item");
            VERIFY_IS_NOT_NULL(spSelectedUIAutomationElement);

            spSelectedUIAutomationElement->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying PositionInSet is 1.");
            VERIFY_IS_TRUE(autoVar.Storage()->lVal == 2);
            spSelectedUIAutomationElement->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying SizeOfSet is 3.");
            VERIFY_IS_TRUE(autoVar.Storage()->lVal == 3);
            spSelectedUIAutomationElement->GetCurrentPropertyValue(UIA_LevelPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying Level is -1.");
            VERIFY_IS_TRUE(autoVar.Storage()->lVal == -1);
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    void ComboBoxAutomationIntegrationTests::ValidateDefaultAutomationNameFallback()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ComboBox^ cbDirect = nullptr;
        xaml_controls::ComboBox^ cbDisplayMember = nullptr;
        xaml_controls::ComboBox^ cbStraightList = nullptr;
        xaml_controls::ComboBox^ cbStraightListWithDataTemplate = nullptr;
        xaml_controls::ComboBox^ cbStraightListWithOldDefault = nullptr;

        RunOnUIThread([&]()
        {
            Platform::Collections::Vector<PersonObject^>^ itemList = ref new Platform::Collections::Vector<PersonObject^>();
            itemList->Append(ref new PersonObject(L"Roger", L"Federer"));

            auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"  <ComboBox x:Name='cbDirect' AutomationProperties.AutomationId='cbDirect' Width='350'> "
                L"    <TextBlock Text='item one' AutomationProperties.Name='test' />"
                L"  </ComboBox>"
                L"  <ComboBox x:Name='cbDisplayMember' AutomationProperties.AutomationId='cbDisplayMember' Width='350' />"
                L"  <ComboBox x:Name='cbStraightList' AutomationProperties.AutomationId='cbStraightList' Width='350' />"
                L"  <ComboBox x:Name='cbStraightListWithDataTemplate' AutomationProperties.AutomationId='cbStraightListWithDataTemplate' Width='350'>"
                L"    <ComboBox.ItemTemplate><DataTemplate><Grid AutomationProperties.Name='{Binding LastName}'><TextBlock Text='{Binding FirstName}'/></Grid></DataTemplate></ComboBox.ItemTemplate>"
                L"  </ComboBox>"
                L"  <ComboBox x:Name='cbStraightListWithOldDefault' AutomationProperties.AutomationId='cbStraightListWithOldDefault' Width='350'>"
                L"    <ComboBox.ItemTemplate><DataTemplate><Grid><TextBlock Text='{Binding FirstName}'/></Grid></DataTemplate></ComboBox.ItemTemplate>"
                L"  </ComboBox>"
                L"</StackPanel>"));

            cbDirect = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"cbDirect"));
            cbDisplayMember = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"cbDisplayMember"));
            cbStraightList = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"cbStraightList"));
            cbStraightListWithDataTemplate = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"cbStraightListWithDataTemplate"));
            cbStraightListWithOldDefault = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"cbStraightListWithOldDefault"));

            cbDisplayMember->ItemsSource = itemList;
            cbDisplayMember->DisplayMemberPath = L"LastName";
            cbStraightList->ItemsSource = itemList;
            cbStraightListWithDataTemplate->ItemsSource = itemList;
            cbStraightListWithOldDefault->ItemsSource = itemList;
            
            cbDirect->SelectedIndex = 0;
            cbDisplayMember->SelectedIndex = 0;
            cbStraightList->SelectedIndex = 0;
            cbStraightListWithDataTemplate->SelectedIndex = 0;
            cbStraightListWithOldDefault->SelectedIndex = 0;

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"cbDirect", L"test");
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"cbDisplayMember", L"Federer");
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"cbStraightList", L"RogerFederer");
        });
        TestServices::WindowHelper->WaitForIdle();
        
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"cbStraightListWithDataTemplate", L"Federer");
        });
        TestServices::WindowHelper->WaitForIdle();
        
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"cbStraightListWithOldDefault", L"Roger");
        });        
    }

    void ComboBoxAutomationIntegrationTests::VerifyAutomationWindowPattern()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto dropDownOpenedEvent = std::make_shared<Event>();
        auto dropDownClosedEvent = std::make_shared<Event>();

        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, Loaded);
        auto dropDownOpenedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
        auto dropDownClosedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);

        xaml_controls::ComboBox^ comboBox;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::Grid^> (xaml_markup::XamlReader::Load(
                LR"(<Grid x:Name="root" xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                       <ComboBox x:Name="comboBox" SelectedIndex="1"  Width="350" AutomationProperties.Name="TestComboBoxName">
                          <TextBlock Text="item one" />
                          <TextBlock Text="item two" />
                          <TextBlock Text="item three" />
                       </ComboBox>
                    </Grid>)"));

            comboBox = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"comboBox"));
            VERIFY_IS_NOT_NULL(comboBox);

            loadedRegistration.Attach(comboBox, [loadedEvent]()
            {
                LOG_OUTPUT(L"ComboBox.Loaded event raised.");
                loadedEvent->Set();
            });

            dropDownOpenedRegistration.Attach(comboBox, [dropDownOpenedEvent]()
            {
                LOG_OUTPUT(L"ComboBox.DropDownOpened event raised.");
                dropDownOpenedEvent->Set();
            });

            dropDownClosedRegistration.Attach(comboBox, [dropDownClosedEvent]()
            {
                LOG_OUTPUT(L"ComboBox.DropDownClosed event raised.");
                dropDownClosedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        LOG_OUTPUT(L"Waiting for ComboBox.Loaded event...");
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBox->IsDropDownOpen = true;
        });

        LOG_OUTPUT(L"Waiting for ComboBox.DropDownOpened event...");
        dropDownOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestComboBoxName";

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationComboBox;
            wrl::ComPtr<IUIAutomationWindowPattern> spUIAutomationComboBoxWindowPattern;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationComboBox);

            LOG_OUTPUT(L"Verifying UIA Client side node for ComboBox exists.");
            VERIFY_IS_NOT_NULL(spUIAutomationComboBox);

            LOG_OUTPUT(L"Verifying that the ComboBox supports the Window pattern when it is opened.");
            spUIAutomationComboBox->GetCurrentPatternAs(UIA_WindowPatternId, __uuidof(IUIAutomationWindowPattern), &spUIAutomationComboBoxWindowPattern);

            VERIFY_IS_NOT_NULL(spUIAutomationComboBoxWindowPattern);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto comboBoxAP = safe_cast<Microsoft::UI::Xaml::Automation::Provider::IWindowProvider^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(comboBox));

            // Verify IWindowProdiver properties
            VERIFY_IS_TRUE(comboBoxAP->IsModal);
            VERIFY_IS_TRUE(comboBoxAP->IsTopmost);
            VERIFY_IS_FALSE(comboBoxAP->Maximizable);
            VERIFY_IS_FALSE(comboBoxAP->Minimizable);
            VERIFY_ARE_EQUAL(comboBoxAP->InteractionState, xaml_automation::WindowInteractionState::Running);
            VERIFY_ARE_EQUAL(comboBoxAP->VisualState, xaml_automation::WindowVisualState::Normal);

            // Verify IWindowProvider methods that don't do anything
            comboBoxAP->Close();
            comboBoxAP->SetVisualState(xaml_automation::WindowVisualState::Normal);
            comboBoxAP->WaitForInputIdle(0 /* milliseconds */);

            comboBox->IsDropDownOpen = false;
        });

        LOG_OUTPUT(L"Waiting for ComboBox.DropDownClosed event...");
        dropDownClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationComboBox;
            wrl::ComPtr<IUIAutomationWindowPattern> spUIAutomationComboBoxWindowPattern;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationComboBox);

            LOG_OUTPUT(L"Verifying UIA Client side node for ComboBox exists.");
            VERIFY_IS_NOT_NULL(spUIAutomationComboBox);

            LOG_OUTPUT(L"Verifying that the ComboBox doesn't support the Window pattern when it is closed.");
            spUIAutomationComboBox->GetCurrentPatternAs(UIA_WindowPatternId, __uuidof(IUIAutomationWindowPattern), &spUIAutomationComboBoxWindowPattern);

            VERIFY_IS_NULL(spUIAutomationComboBoxWindowPattern);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void ComboBoxAutomationIntegrationTests::VerifyClosedComboBoxReportsCorrectNameWithDisplayMemberPath()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        Platform::String^ firstNameString = L"Roger";
        Platform::String^ lastNameString = L"Federer";

        RunOnUIThread([&]()
        {
            Platform::Collections::Vector<PersonObject^>^ itemList = ref new Platform::Collections::Vector<PersonObject^>();
            itemList->Append(ref new PersonObject(firstNameString, lastNameString));

            auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"  <ComboBox x:Name='comboBox' AutomationProperties.AutomationId='comboBox' Width='350' />"
                L"</StackPanel>"));

            comboBox = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"comboBox"));

            comboBox->ItemsSource = itemList;
            comboBox->DisplayMemberPath = L"LastName";
            comboBox->SelectedIndex = 0;

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"comboBox", lastNameString);
        });
        TestServices::WindowHelper->WaitForIdle(); 

        // Open and close the ComboBox to realize the items. 
        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Programmatic);
        ComboBoxHelper::CloseComboBox(comboBox);

        // After opening, the items have been realized. Ensure that the realized item still reports the correct value.
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"comboBox", lastNameString);
        });
        TestServices::WindowHelper->WaitForIdle(); 
    }

    void ComboBoxAutomationIntegrationTests::VerifyFaceplateContentPresenterAutomationPeerName()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        Platform::Collections::Vector<Platform::String^>^ itemList = nullptr;

        RunOnUIThread([&]()
        {
            itemList = ref new Platform::Collections::Vector<Platform::String^>();
            itemList->Append(L"Bandol");
            itemList->Append(L"Cassis");
            itemList->Append(L"Cogolin");
            itemList->Append(L"Gassin");
            itemList->Append(L"Grimaux");
            itemList->Append(L"Ramatuelle");
            itemList->Append(L"Toulon");

            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"  <ComboBox x:Name='comboBox' AutomationProperties.AutomationId='comboBox' Width='150' />"
                L"</StackPanel>"));

            comboBox = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"comboBox"));
            comboBox->ItemsSource = itemList;
            comboBox->SelectedIndex = 0;

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        for (int i = 0; i < 6; i++)
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                VerifySelectedUIAutomationElementNameMatchesExpectedString(L"comboBox", itemList->GetAt(i));
            });
            
            TestServices::WindowHelper->WaitForIdle();
            
            RunOnUIThread([&]()
            {
                comboBox->SelectedIndex++;
            });

            TestServices::WindowHelper->WaitForIdle();            
        }
    }

    void ComboBoxAutomationIntegrationTests::VerifyClosedComboBoxReportsCorrectAutomationNameWhenSet()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        Platform::String^ firstNameString = L"Roger";
        Platform::String^ lastNameString = L"Federer";

        RunOnUIThread([&]()
        {
            Platform::Collections::Vector<PersonObject^>^ itemList = ref new Platform::Collections::Vector<PersonObject^>();
            itemList->Append(ref new PersonObject(firstNameString, lastNameString));

            auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                LR"(<StackPanel x:Name="root" xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                        <ComboBox x:Name="comboBox" AutomationProperties.AutomationId='comboBox' Width="350">
                            <ComboBox.ItemTemplate>
                                <DataTemplate>
                                    <StackPanel Orientation="Horizontal" AutomationProperties.Name="{Binding FirstName}">
                                        <Rectangle Width="20" Height="20" Fill="Orange" />
                                        <TextBlock Text="{Binding FirstName}" />
                                    </StackPanel>
                                </DataTemplate>
                            </ComboBox.ItemTemplate>
                        </ComboBox>
                    </StackPanel>)"));

            comboBox = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"comboBox"));

            comboBox->ItemsSource = itemList;
            comboBox->SelectedIndex = 0;

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"comboBox", firstNameString);
        });
        TestServices::WindowHelper->WaitForIdle(); 

        // Open and close the ComboBox to realize the items. 
        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Programmatic);
        ComboBoxHelper::CloseComboBox(comboBox);

        // After opening, the items have been realized. Ensure that the realized item still reports the correct value.
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifySelectedUIAutomationElementNameMatchesExpectedString(L"comboBox", firstNameString);
        });
        TestServices::WindowHelper->WaitForIdle(); 
    }
    
    void ComboBoxAutomationIntegrationTests::VerifyComboBoxDoesNotStopHeaderNavigation()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"FirstTextBox";

        RunOnUIThread([&]()
        {
            auto rootPanel = dynamic_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"  <TextBox AutomationProperties.Name='FirstTextBox' />"
                L"  <TextBlock Text='First heading' AutomationProperties.HeadingLevel='Level1' />"
                L"  <TextBlock Text='Second heading' AutomationProperties.HeadingLevel='Level1' />"
                L"  <ComboBox AutomationProperties.Name='TestComboBox' SelectedIndex='0' Width='350'>"
                L"    <ComboBoxItem AutomationProperties.Name='ComboBoxItem1'>Item 1</ComboBoxItem>"
                L"    <ComboBoxItem AutomationProperties.Name='ComboBoxItem2'>Item 2</ComboBoxItem>"
                L"    <ComboBoxItem AutomationProperties.Name='ComboBoxItem3'>Item 3</ComboBoxItem>"
                L"  </ComboBox>"
                L"  <TextBlock Text='Third heading' AutomationProperties.HeadingLevel='Level1' />"
                L"  <TextBox />"
                L"</StackPanel>"));

            loadedRegistration.Attach(rootPanel, [loadedEvent]()
            {
                LOG_OUTPUT(L"StackPanel.Loaded event raised.");
                loadedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        LOG_OUTPUT(L"Waiting for StackPanel.Loaded event...");
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomation> automation;
            wrl::ComPtr<IUIAutomationElement> currentElement;
            wrl::ComPtr<IUIAutomationElement> windowElement;
            wrl::ComPtr<IUIAutomationElementArray> headers;
            int headerCount;

            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            automationClientManager->GetAutomation(&automation);
            LOG_OUTPUT(L"Verifying IUIAutomation for TextBox exists.");
            VERIFY_IS_NOT_NULL(automation);

            automationClientManager->GetCurrentUIAutomationElement(&currentElement);
            LOG_OUTPUT(L"Verifying IUIAutomationElement for TextBox exists.");
            VERIFY_IS_NOT_NULL(currentElement);

            windowElement.Attach(automationClientManager->GetParent(currentElement.Get()));
            
            wrl::ComPtr<IUIAutomationCondition> hasNoHeadingCondition;
            Common::AutoVariant headingLevel;
            headingLevel.SetInt(HeadingLevel_None);
            
            THROW_IF_FAILED(automation->CreatePropertyCondition(UIA_HeadingLevelPropertyId, *(headingLevel.Storage()), &hasNoHeadingCondition));

            wrl::ComPtr<IUIAutomationCondition> searchCondition;
            THROW_IF_FAILED(automation->CreateNotCondition(hasNoHeadingCondition.Get(), &searchCondition));
            LogThrow_IfFailed(windowElement->FindAll(TreeScope_Subtree, searchCondition.Get(), &headers));
            LogThrow_IfFailed(headers->get_Length(&headerCount));
            VERIFY_ARE_EQUAL(3, headerCount);
            
            wrl::ComPtr<IUIAutomationElement> headerItem;
            AutoBSTR name;
            
            LogThrow_IfFailed(headers->GetElement(0, &headerItem));
            headerItem->get_CurrentName(name.ReleaseAndGetAddressOf());
            AutoBSTR::VerifyAreEqual(L"First heading", name);
            
            LogThrow_IfFailed(headers->GetElement(1, &headerItem));
            headerItem->get_CurrentName(name.ReleaseAndGetAddressOf());
            AutoBSTR::VerifyAreEqual(L"Second heading", name);
            
            LogThrow_IfFailed(headers->GetElement(2, &headerItem));
            headerItem->get_CurrentName(name.ReleaseAndGetAddressOf());
            AutoBSTR::VerifyAreEqual(L"Third heading", name);
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    void ComboBoxAutomationIntegrationTests::VerifyEditableComboBoxHasTextBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ defaultComboBox = nullptr;
        xaml_controls::ComboBox^ editableComboBox = nullptr;

        RunOnUIThread([&]()
        {
            auto stackPanel = ref new xaml_controls::StackPanel();
            defaultComboBox = ref new xaml_controls::ComboBox();
            editableComboBox = ref new xaml_controls::ComboBox();
            editableComboBox->IsEditable = true;

            stackPanel->Children->Append(defaultComboBox);
            stackPanel->Children->Append(editableComboBox);
            TestServices::WindowHelper->WindowContent = stackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Verify default ComboBox's AutomationPeer has no children.");
            auto defaultComboBoxAutomationPeer = xaml_automation_peers::ComboBoxAutomationPeer::CreatePeerForElement(defaultComboBox);
            VERIFY_ARE_EQUAL(defaultComboBoxAutomationPeer->GetChildren()->Size, 0u);

            LOG_OUTPUT(L"Verify editable ComboBox's AutomationPeer has one child and that it is a TextBox.");
            auto editableComboBoxAutomationPeer = xaml_automation_peers::ComboBoxAutomationPeer::CreatePeerForElement(editableComboBox);
            VERIFY_ARE_EQUAL(editableComboBoxAutomationPeer->GetChildren()->Size, 1u);
            auto textBoxAutomationPeer = dynamic_cast<xaml_automation_peers::TextBoxAutomationPeer^>(editableComboBoxAutomationPeer->GetChildren()->GetAt(0));
            VERIFY_IS_NOT_NULL(textBoxAutomationPeer);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void ComboBoxAutomationIntegrationTests::VerifyAutomationNameFromHeaderElement()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ComboBox^ dataHeaderComboBox = nullptr;
        xaml_controls::TextBlock^ label = nullptr;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                        <TextBlock x:Name="label" Text="Label" />
                        <ComboBox x:Name="comboBox" Width="350">
                            <ComboBox.Header>
                                <TextBlock Text="Font" />
                            </ComboBox.Header>
                        </ComboBox>
                        <ComboBox x:Name="dataHeaderComboBox" Width="350">
                            <ComboBox.HeaderTemplate>
                                <DataTemplate>
                                    <TextBlock Text="{Binding LastName}" />
                                </DataTemplate>
                            </ComboBox.HeaderTemplate>
                        </ComboBox>
                    </StackPanel>)"));

            label = safe_cast<xaml_controls::TextBlock^>(rootPanel->FindName(L"label"));
            comboBox = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"comboBox"));
            dataHeaderComboBox = safe_cast<xaml_controls::ComboBox^>(rootPanel->FindName(L"dataHeaderComboBox"));
            dataHeaderComboBox->Header = ref new PersonObject(L"Roger", L"Federer");

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto comboBoxAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(comboBox);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Font"), comboBoxAP->GetName(), L"The header is a TextBlock.");

            safe_cast<xaml_controls::TextBlock^>(comboBox->Header)->Text = L"Font family";
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Font family"), comboBoxAP->GetName(), L"The text of the TextBlock changed.");

            comboBox->Header = L"Color";
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Color"), comboBoxAP->GetName(), L"The header is a string.");

            comboBox->Header = nullptr;
            VERIFY_ARE_EQUAL(ref new Platform::String(L""), comboBoxAP->GetName(), L"There is no header.");

            auto newHeader = ref new xaml_controls::TextBlock();
            newHeader->Text = L"Size";
            comboBox->Header = newHeader;
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Size"), comboBoxAP->GetName(), L"The header is another TextBlock.");

            xaml_automation::AutomationProperties::SetLabeledBy(comboBox, label);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Label"), comboBoxAP->GetName(), L"A label wins over the header.");

            xaml_automation::AutomationProperties::SetName(comboBox, L"App name");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"App name"), comboBoxAP->GetName(), L"A name from the app wins over both.");

            auto dataHeaderComboBoxAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(dataHeaderComboBox);
            VERIFY_ARE_EQUAL(ref new Platform::String(L""), dataHeaderComboBoxAP->GetName(), L"The string form of a data object is not a name.");
        });
    }

    void ComboBoxAutomationIntegrationTests::VerifyEditableComboBoxAndTextBoxNamesFromHeaderElement()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = safe_cast<xaml_controls::ComboBox^>(xaml_markup::XamlReader::Load(
                LR"(<ComboBox xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" IsEditable="True" Width="350">
                        <ComboBox.Header>
                            <TextBlock Text="Font" />
                        </ComboBox.Header>
                    </ComboBox>)"));

            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto comboBoxAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(comboBox);
            auto textBoxAP = dynamic_cast<xaml_automation_peers::TextBoxAutomationPeer^>(comboBoxAP->GetChildren()->GetAt(0));
            VERIFY_IS_NOT_NULL(textBoxAP);

            VERIFY_ARE_EQUAL(ref new Platform::String(L"Font"), textBoxAP->GetName(), L"The TextBox, which has the focus while the user types.");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Font"), comboBoxAP->GetName(), L"The ComboBox around it.");
        });
    }
    
    void ComboBoxAutomationIntegrationTests::VerifySelectedUIAutomationElementNameMatchesExpectedString(Platform::String^ automationId, Platform::String^ expectedString)
    {
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_AutomationID = automationId->Data();

        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomationSelectionPattern> spUIAutomationSelectionPattern;

        auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoId(uiaInfo);
        spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

        VERIFY_IS_NOT_NULL(spUIAutomationElement);
        LogThrow_IfFailedWithMessage(spUIAutomationElement->GetCurrentPatternAs(UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern), &spUIAutomationSelectionPattern), L"Failed getting Selection Pattern.");

        wrl::ComPtr<IUIAutomationElementArray> spCurrentUIASelection;
        LogThrow_IfFailedWithMessage(spUIAutomationSelectionPattern->GetCurrentSelection(&spCurrentUIASelection), L"Failed while getting selected Items.");

        Common::AutoVariant selectedUIAutomationElementName;
        wrl::ComPtr<IUIAutomationElement> spSelectedUIAutomationElement;
        LOG_OUTPUT(L"Get the selected element in ComboBox");
        LogThrow_IfFailedWithMessage(spCurrentUIASelection->GetElement(0, &spSelectedUIAutomationElement), L"Failed while getting selected item");
        
        VERIFY_IS_NOT_NULL(spSelectedUIAutomationElement);
        spSelectedUIAutomationElement->GetCurrentPropertyValue(UIA_NamePropertyId, selectedUIAutomationElementName.ReleaseAndGetAddressOf());
        
        VERIFY_IS_TRUE(expectedString->Data(), (selectedUIAutomationElementName.Storage())->bstrVal);
    }

    void ComboBoxAutomationIntegrationTests::VerifyScrolledOutComboBoxAnd3DElementReportOffscreen()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::ComboBox^ visibleCombo = nullptr;
        xaml_controls::ComboBox^ partialCombo = nullptr;
        xaml_controls::Button^ offscreenButton = nullptr;
        xaml_controls::ComboBox^ offscreenCombo = nullptr;
        xaml_controls::Border^ offscreen3DBorder = nullptr;

        RunOnUIThread([&]()
        {
            scrollViewer = ref new xaml_controls::ScrollViewer();
            scrollViewer->Width = 300;
            scrollViewer->Height = 200;
            scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;

            auto panel = ref new xaml_controls::StackPanel();

            visibleCombo = ref new xaml_controls::ComboBox();
            visibleCombo->Height = 32;
            visibleCombo->Items->Append(L"Top");
            panel->Children->Append(visibleCombo);

            // Push partialCombo so it straddles the 200px viewport bottom (y = 184..216).
            auto spacer1 = ref new xaml_controls::Border();
            spacer1->Height = 152;
            panel->Children->Append(spacer1);

            partialCombo = ref new xaml_controls::ComboBox();
            partialCombo->Height = 32;
            partialCombo->Items->Append(L"Partial");
            panel->Children->Append(partialCombo);

            // Push the remaining controls far below the 200px viewport (y >= 516).
            auto spacer2 = ref new xaml_controls::Border();
            spacer2->Height = 300;
            panel->Children->Append(spacer2);

            offscreenButton = ref new xaml_controls::Button();
            offscreenButton->Content = L"BelowButton";
            offscreenButton->Height = 32;
            panel->Children->Append(offscreenButton);

            offscreenCombo = ref new xaml_controls::ComboBox();
            offscreenCombo->Height = 32;
            offscreenCombo->Items->Append(L"BelowCombo");
            panel->Children->Append(offscreenCombo);

            offscreen3DBorder = ref new xaml_controls::Border();
            offscreen3DBorder->Width = 100;
            offscreen3DBorder->Height = 32;
            offscreen3DBorder->Translation = ::Windows::Foundation::Numerics::float3(0.0f, 0.0f, 1.0f);
            xaml_automation::AutomationProperties::SetName(offscreen3DBorder, L"Below3DBorder");
            panel->Children->Append(offscreen3DBorder);

            scrollViewer->Content = panel;
            TestServices::WindowHelper->WindowContent = scrollViewer;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto svPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scrollViewer);
            auto visiblePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(visibleCombo);
            auto partialPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(partialCombo);
            auto offButtonPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(offscreenButton);
            auto offComboPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(offscreenCombo);
            auto off3DPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(offscreen3DBorder);

            VERIFY_IS_FALSE(visiblePeer->IsOffscreen(), L"Top ComboBox inside ScrollViewer viewport must not be offscreen.");
            VERIFY_IS_TRUE(offButtonPeer->IsOffscreen(), L"Control Button scrolled below viewport must report IsOffscreen=true.");
            VERIFY_IS_TRUE(offComboPeer->IsOffscreen(), L"ComboBox scrolled below viewport must report IsOffscreen=true.");
            VERIFY_IS_TRUE(off3DPeer->IsOffscreen(), L"Element with 3D Translation scrolled below viewport must report IsOffscreen=true.");

            const wf::Rect visibleBounds = visiblePeer->GetBoundingRectangle();
            const wf::Rect partialBounds = partialPeer->GetBoundingRectangle();
            VERIFY_IS_FALSE(partialPeer->IsOffscreen(), L"Partially visible ComboBox at viewport bottom must not be offscreen.");
            VERIFY_IS_GREATER_THAN(partialBounds.Height, 0.0f);
            VERIFY_IS_LESS_THAN(partialBounds.Height, visibleBounds.Height * 0.75f,
                L"Partially visible ComboBox UIA bounds must be clipped to roughly half its unclipped height.");

            scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(500.0), nullptr, true);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto visiblePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(visibleCombo);
            auto offComboPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(offscreenCombo);
            auto off3DPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(offscreen3DBorder);

            VERIFY_IS_TRUE(visiblePeer->IsOffscreen(), L"Top ComboBox scrolled above viewport must report IsOffscreen=true.");
            VERIFY_IS_FALSE(offComboPeer->IsOffscreen(), L"Bottom ComboBox scrolled into viewport must report IsOffscreen=false.");
            VERIFY_IS_FALSE(off3DPeer->IsOffscreen(), L"3D-translated element scrolled into viewport must report IsOffscreen=false.");
        });

        // Verify an outer PerspectiveTransform3D projects a negative-Z child into its clipped ancestor's
        // world-space bounds (clipped in world space rather than prematurely in local space), while a
        // child that still projects outside the clip reports IsOffscreen=true.
        xaml_controls::Border^ projectedInside = nullptr;
        xaml_controls::Border^ projectedOutside = nullptr;

        RunOnUIThread([&]()
        {
            auto perspectiveRoot = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                          xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                          Width="400" Height="400">
                        <Grid.Transform3D>
                            <PerspectiveTransform3D Depth="500" />
                        </Grid.Transform3D>
                        <Canvas Width="200" Height="200" HorizontalAlignment="Center" VerticalAlignment="Center">
                            <Canvas.Clip>
                                <RectangleGeometry Rect="0,0,200,200" />
                            </Canvas.Clip>
                            <Border x:Name="projectedInside" Canvas.Left="220" Canvas.Top="80" Width="40" Height="40"
                                    Background="Blue" AutomationProperties.Name="ProjectedInside">
                                <Border.Transform3D>
                                    <CompositeTransform3D TranslateZ="-400" />
                                </Border.Transform3D>
                            </Border>
                            <Border x:Name="projectedOutside" Canvas.Left="350" Canvas.Top="80" Width="40" Height="40"
                                    Background="Red" AutomationProperties.Name="ProjectedOutside">
                                <Border.Transform3D>
                                    <CompositeTransform3D TranslateZ="-400" />
                                </Border.Transform3D>
                            </Border>
                        </Canvas>
                    </Grid>)"));

            projectedInside = safe_cast<xaml_controls::Border^>(perspectiveRoot->FindName(L"projectedInside"));
            projectedOutside = safe_cast<xaml_controls::Border^>(perspectiveRoot->FindName(L"projectedOutside"));
            VERIFY_IS_NOT_NULL(projectedInside);
            VERIFY_IS_NOT_NULL(projectedOutside);
            TestServices::WindowHelper->WindowContent = perspectiveRoot;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto insidePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(projectedInside);
            auto outsidePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(projectedOutside);

            VERIFY_IS_FALSE(insidePeer->IsOffscreen(),
                L"Negative-Z child projected inside its clipped ancestor by outer PerspectiveTransform3D must not be offscreen.");
            const wf::Rect insideBounds = insidePeer->GetBoundingRectangle();
            VERIFY_IS_GREATER_THAN(insideBounds.Width, 0.0f);
            VERIFY_IS_GREATER_THAN(insideBounds.Height, 0.0f);

            VERIFY_IS_TRUE(outsidePeer->IsOffscreen(),
                L"Negative-Z child that still projects outside its clipped ancestor in world space must report IsOffscreen=true.");
        });

        // Verify a rotated clipped ancestor (!clipPoly.IsRect() -> ClipToPolygon) clips a 3D-translated child cleanly.
        xaml_controls::Border^ rotatedInside = nullptr;
        xaml_controls::Border^ rotatedOutside = nullptr;

        RunOnUIThread([&]()
        {
            auto rotatedRoot = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                          xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                          Width="400" Height="400">
                        <Canvas Width="120" Height="120" HorizontalAlignment="Center" VerticalAlignment="Center"
                                RenderTransformOrigin="0.5,0.5">
                            <Canvas.RenderTransform>
                                <RotateTransform Angle="45" />
                            </Canvas.RenderTransform>
                            <Canvas.Clip>
                                <RectangleGeometry Rect="0,0,120,120" />
                            </Canvas.Clip>
                            <Border x:Name="rotatedInside" Canvas.Left="20" Canvas.Top="20" Width="40" Height="40"
                                    Translation="0,0,1" Background="Green" AutomationProperties.Name="RotatedInside" />
                            <Border x:Name="rotatedOutside" Canvas.Left="200" Canvas.Top="20" Width="40" Height="40"
                                    Translation="0,0,1" Background="Orange" AutomationProperties.Name="RotatedOutside" />
                        </Canvas>
                    </Grid>)"));

            rotatedInside = safe_cast<xaml_controls::Border^>(rotatedRoot->FindName(L"rotatedInside"));
            rotatedOutside = safe_cast<xaml_controls::Border^>(rotatedRoot->FindName(L"rotatedOutside"));
            VERIFY_IS_NOT_NULL(rotatedInside);
            VERIFY_IS_NOT_NULL(rotatedOutside);
            TestServices::WindowHelper->WindowContent = rotatedRoot;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto insidePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(rotatedInside);
            auto outsidePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(rotatedOutside);

            VERIFY_IS_FALSE(insidePeer->IsOffscreen(),
                L"3D-translated child inside a rotated clipped ancestor must not be offscreen.");
            VERIFY_IS_TRUE(outsidePeer->IsOffscreen(),
                L"3D-translated child outside a rotated clipped ancestor must report IsOffscreen=true.");
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ComboBox
