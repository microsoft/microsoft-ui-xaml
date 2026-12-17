// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <HeadingLevelIntegrationTests.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    struct HeadingLevelTestData
    {
        bool supplyHeadingLevel;
        Platform::String^ headingLevel;
        xaml_automation_peers::AutomationHeadingLevel typedHeadingLevel;
    };

    HeadingLevelTestData g_TestData[] =
    {
        // TestCase                             SupplyFD    headingLevel    typedHeadingLevel
        /* HeadingLevelNone */                  { true,     "0",            xaml_automation_peers::AutomationHeadingLevel::None},
        /* HeadingLevel_1 */                    { true,     "1",            xaml_automation_peers::AutomationHeadingLevel::Level1},
        /* HeadingLevel_2 */                    { true,     "2",            xaml_automation_peers::AutomationHeadingLevel::Level2 },
        /* HeadingLevel_3 */                    { true,     "3",            xaml_automation_peers::AutomationHeadingLevel::Level3 },
        /* HeadingLevel_4 */                    { true,     "4",            xaml_automation_peers::AutomationHeadingLevel::Level4 },
        /* HeadingLevel_5 */                    { true,     "5",            xaml_automation_peers::AutomationHeadingLevel::Level5 },
        /* HeadingLevel_6 */                    { true,     "6",            xaml_automation_peers::AutomationHeadingLevel::Level6 },
        /* HeadingLevel_7 */                    { true,     "7",            xaml_automation_peers::AutomationHeadingLevel::Level7 },
        /* HeadingLevel_8 */                    { true,     "8",            xaml_automation_peers::AutomationHeadingLevel::Level8 },
        /* HeadingLevel_9 */                    { true,     "9",            xaml_automation_peers::AutomationHeadingLevel::Level9 },
        /* HeadingLevelNotSet */                { false,    nullptr,        xaml_automation_peers::AutomationHeadingLevel::None},
    };

    bool HeadingLevelIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool HeadingLevelIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool HeadingLevelIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void HeadingLevelIntegrationTests::VerifyHeadingLevelNone()
    {
        ExecuteScenarios(HeadingLevelNone);
    }

    void HeadingLevelIntegrationTests::VerifyAllHeadingLevels()
    {
        for (int i = 0; i < 9; i++)
        {
            // HeadingLevel_1...HeadingLevel_9.
            TestCase tc = static_cast<TestCase>(static_cast<int>(HeadingLevel_1)+i);
            ExecuteScenarios(tc);
        }
    }

    void HeadingLevelIntegrationTests::VerifyUnsetHeadingLevel()
    {
        ExecuteScenarios(HeadingLevelNotSet);
    }

    void HeadingLevelIntegrationTests::VerifyContentPresenterForwardsHeadingLevelToDefaultTextBlock()
    {
        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        xaml_controls::ContentPresenter^ headingPresenter = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                "<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                "    <ContentPresenter x:Name='HeadingPresenter' Content='PresenterHeadingText' AutomationProperties.HeadingLevel='Level2' />"
                "    <ContentPresenter Content='PresenterPlainText' />"
                "</StackPanel>"));
            headingPresenter = safe_cast<xaml_controls::ContentPresenter^>(root->FindName("HeadingPresenter"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto getHeadingLevel = [](const wchar_t* name)
        {
            HEADINGLEVELID headingLevel = 0;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                Automation::AutomationClient::UIAElementInfo uiaInfo;
                uiaInfo.m_Name = name;
                auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                wrl::ComPtr<IUIAutomationElement> element;
                automationClientManager->GetCurrentUIAutomationElement(&element);
                VERIFY_IS_NOT_NULL(element.Get());
                if (!element) { return; }

                wrl::ComPtr<IUIAutomationElement8> element8;
                VERIFY_SUCCEEDED(element.As(&element8));
                VERIFY_SUCCEEDED(element8->get_CurrentHeadingLevel(&headingLevel));
            });
            LOG_OUTPUT(L"'%s' HeadingLevel: %d", name, headingLevel);
            return headingLevel;
        };

        // Log every sub-case instead of stopping at the first failure, so a fix-revert run shows each one.
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions;

        LOG_OUTPUT(L"HeadingLevel set in markup on the ContentPresenter is reported by its default TextBlock.");
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel2), getHeadingLevel(L"PresenterHeadingText"));

        LOG_OUTPUT(L"A ContentPresenter without HeadingLevel does not make its default TextBlock a heading.");
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel_None), getHeadingLevel(L"PresenterPlainText"));

        LOG_OUTPUT(L"Changing HeadingLevel on the ContentPresenter after its TextBlock exists updates the TextBlock.");
        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetHeadingLevel(headingPresenter, xaml_automation_peers::AutomationHeadingLevel::Level3);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel3), getHeadingLevel(L"PresenterHeadingText"));

        LOG_OUTPUT(L"Changing the string content keeps the heading level.");
        RunOnUIThread([&]()
        {
            headingPresenter->Content = ref new Platform::String(L"PresenterNewText");
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel3), getHeadingLevel(L"PresenterNewText"));

        LOG_OUTPUT(L"A HeadingLevel change while Content is null reaches the TextBlock that is reused when string content comes back.");
        RunOnUIThread([&]()
        {
            headingPresenter->Content = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetHeadingLevel(headingPresenter, xaml_automation_peers::AutomationHeadingLevel::Level4);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            headingPresenter->Content = ref new Platform::String(L"PresenterRestoredText");
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"PresenterRestoredText"));

        LOG_OUTPUT(L"Switching to UIElement content and back to a string recreates the TextBlock with the heading level.");
        RunOnUIThread([&]()
        {
            headingPresenter->Content = ref new xaml_controls::Border();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            headingPresenter->Content = ref new Platform::String(L"PresenterAfterElementText");
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"PresenterAfterElementText"));

        LOG_OUTPUT(L"Non-string, non-UIElement content (a boxed int) also gets the heading level.");
        RunOnUIThread([&]()
        {
            headingPresenter->Content = 4242;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"4242"));

        LOG_OUTPUT(L"Clearing HeadingLevel on the ContentPresenter makes the TextBlock a non-heading again.");
        RunOnUIThread([&]()
        {
            headingPresenter->ClearValue(xaml_automation::AutomationProperties::HeadingLevelProperty);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel_None), getHeadingLevel(L"4242"));
    }

    void HeadingLevelIntegrationTests::VerifyContentPresenterDoesNotForwardHeadingLevelToAppTemplateTextBlock()
    {
        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        xaml_controls::ContentPresenter^ presenter = nullptr;
        xaml_controls::TextBlock^ appTextBlock = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                "<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                "    <ContentPresenter x:Name='TemplatedPresenter' Content='AppTemplateText' AutomationProperties.HeadingLevel='Level2'>"
                "        <ContentPresenter.ContentTemplate>"
                "            <DataTemplate><TextBlock Text='{Binding}' /></DataTemplate>"
                "        </ContentPresenter.ContentTemplate>"
                "    </ContentPresenter>"
                "</StackPanel>"));
            presenter = safe_cast<xaml_controls::ContentPresenter^>(root->FindName("TemplatedPresenter"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto getAppTextBlockHeadingLevel = [&]()
        {
            xaml_automation_peers::AutomationHeadingLevel level = xaml_automation_peers::AutomationHeadingLevel::None;
            RunOnUIThread([&]()
            {
                level = xaml_automation::AutomationProperties::GetHeadingLevel(appTextBlock);
            });
            LOG_OUTPUT(L"App template TextBlock HeadingLevel: %d", static_cast<int>(level));
            return static_cast<int>(level);
        };

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(presenter));
            appTextBlock = safe_cast<xaml_controls::TextBlock^>(xaml_media::VisualTreeHelper::GetChild(presenter, 0));
        });

        // Log every sub-case instead of stopping at the first failure, so a fix-revert run shows each one.
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions;

        LOG_OUTPUT(L"HeadingLevel on the presenter is not copied to the root TextBlock of an app ContentTemplate.");
        VERIFY_ARE_EQUAL(static_cast<int>(xaml_automation_peers::AutomationHeadingLevel::None), getAppTextBlockHeadingLevel());

        LOG_OUTPUT(L"Changing the presenter's HeadingLevel does not reach the app's TextBlock.");
        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetHeadingLevel(presenter, xaml_automation_peers::AutomationHeadingLevel::Level3);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<int>(xaml_automation_peers::AutomationHeadingLevel::None), getAppTextBlockHeadingLevel());

        LOG_OUTPUT(L"Clearing ContentTemplate while a template selector changes the presenter's HeadingLevel does not reach the old app TextBlock.");
        RunOnUIThread([&]()
        {
            presenter->ContentTemplateSelector = ref new HeadingLevelChangingSelector();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            presenter->ContentTemplate = nullptr;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_automation_peers::AutomationHeadingLevel::Level5), static_cast<int>(xaml_automation::AutomationProperties::GetHeadingLevel(presenter)));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<int>(xaml_automation_peers::AutomationHeadingLevel::None), getAppTextBlockHeadingLevel());

        LOG_OUTPUT(L"The TextBlock created for the default template afterwards gets the presenter's HeadingLevel.");
        HEADINGLEVELID headingLevel = 0;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"AppTemplateText";
            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            wrl::ComPtr<IUIAutomationElement> element;
            automationClientManager->GetCurrentUIAutomationElement(&element);
            VERIFY_IS_NOT_NULL(element.Get());
            if (!element) { return; }

            wrl::ComPtr<IUIAutomationElement8> element8;
            VERIFY_SUCCEEDED(element.As(&element8));
            VERIFY_SUCCEEDED(element8->get_CurrentHeadingLevel(&headingLevel));
        });
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel5), headingLevel);
    }

    void HeadingLevelIntegrationTests::VerifyClearingPresenterHeadingRestoresImplicitTextBlockStyle()
    {
        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        xaml_controls::ContentPresenter^ presenter = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                "<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                "    <StackPanel.Resources>"
                "        <Style TargetType='TextBlock'>"
                "            <Setter Property='AutomationProperties.HeadingLevel' Value='Level4' />"
                "        </Style>"
                "    </StackPanel.Resources>"
                "    <ContentPresenter x:Name='ChangedPresenter' Content='StyledChangedHeading' />"
                "    <ContentPresenter Content='StyledControlHeading' />"
                "</StackPanel>"));
            presenter = safe_cast<xaml_controls::ContentPresenter^>(root->FindName("ChangedPresenter"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto getHeadingLevel = [](const wchar_t* name)
        {
            HEADINGLEVELID headingLevel = 0;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                Automation::AutomationClient::UIAElementInfo uiaInfo;
                uiaInfo.m_Name = name;
                uiaInfo.m_cType = UIA_TextControlTypeId;
                auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                wrl::ComPtr<IUIAutomationElement> element;
                automationClientManager->GetCurrentUIAutomationElement(&element);
                VERIFY_IS_NOT_NULL(element.Get());
                if (!element) { return; }

                wrl::ComPtr<IUIAutomationElement8> element8;
                VERIFY_SUCCEEDED(element.As(&element8));
                if (!element8) { return; }
                VERIFY_SUCCEEDED(element8->get_CurrentHeadingLevel(&headingLevel));
            });
            LOG_OUTPUT(L"'%s' HeadingLevel: %d", name, headingLevel);
            return headingLevel;
        };

        LOG_OUTPUT(L"The app's implicit TextBlock style supplies Level4 before the presenter is changed.");
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"StyledChangedHeading"));
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"StyledControlHeading"));

        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetHeadingLevel(presenter, xaml_automation_peers::AutomationHeadingLevel::Level2);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            presenter->ClearValue(xaml_automation::AutomationProperties::HeadingLevelProperty);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"After ClearValue, the changed presenter must again match the untouched presenter's implicit TextBlock style.");
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"StyledControlHeading"));
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel4), getHeadingLevel(L"StyledChangedHeading"));
    }

    void HeadingLevelIntegrationTests::ExecuteScenarios(TestCase tc)
    {
        VerifyAutomationPropertiesMarkup(tc);
        LOG_OUTPUT(L"\r\n");
        VerifyAutomationPropertiesCodebehind(tc);
        LOG_OUTPUT(L"\r\n");
        VerifyAutomationPeer(tc);
    }

    void HeadingLevelIntegrationTests::VerifyAutomationPropertiesMarkup(TestCase test)
    {
        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        LOG_OUTPUT(L"Verifying HeadingLevel added from AutomationProperties in markup");

        Automation::AutomationClient::UIAElementInfo uiaInfoTarget;
        uiaInfoTarget.m_Name = L"HeadingLevelButton";
        uiaInfoTarget.m_AutomationID = L"HeadingLevelButton";
        uiaInfoTarget.m_cType = UIA_ButtonControlTypeId;

        RunOnUIThread([&]()
        {
            Platform::String^ xaml =
                "<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                "    <Button AutomationProperties.Name='HeadingLevelButton' x:Name='HeadingLevelButton'";

            if (g_TestData[test].supplyHeadingLevel)
            {
                xaml += " AutomationProperties.HeadingLevel='" + g_TestData[test].headingLevel + "'";
            }

            xaml += " />"
                "</StackPanel>";

            TestServices::WindowHelper->WindowContent = static_cast<xaml::UIElement^>(xaml_markup::XamlReader::Load(xaml));
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifyClient(test, uiaInfoTarget);
        });
    }

    void HeadingLevelIntegrationTests::VerifyAutomationPropertiesCodebehind(TestCase test)
    {
        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        LOG_OUTPUT(L"Verifying HeadingLevel added from AutomationProperties in codebehind");

        xaml_controls::StackPanel^ stackPanel;
        xaml_controls::Button^ button;

        Automation::AutomationClient::UIAElementInfo uiaInfoTarget;
        uiaInfoTarget.m_Name = L"HeadingLevelButton";
        uiaInfoTarget.m_AutomationID = L"HeadingLevelButton";
        uiaInfoTarget.m_cType = UIA_ButtonControlTypeId;

        RunOnUIThread([&]()
        {
            stackPanel = ref new xaml_controls::StackPanel;
            button = ref new xaml_controls::Button;

            xaml_automation::AutomationProperties::SetName(button, ref new Platform::String(uiaInfoTarget.m_Name));

            if (g_TestData[test].supplyHeadingLevel)
            {
                xaml_automation::AutomationProperties::SetHeadingLevel(button, g_TestData[test].typedHeadingLevel);
            }

            stackPanel->Children->Append(button);
            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifyClient(test, uiaInfoTarget);
        });
    }

    void HeadingLevelIntegrationTests::VerifyAutomationPeer(TestCase test)
    {

        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        LOG_OUTPUT(L"Verifying HeadingLevel added from AutomationPeer");

        xaml_controls::StackPanel^ stackPanel;
        xaml_controls::Button^ button;

        Automation::AutomationClient::UIAElementInfo uiaInfoTarget;
        uiaInfoTarget.m_Name = L"HeadingLevelButton";
        uiaInfoTarget.m_AutomationID = L"HeadingLevelButton";
        uiaInfoTarget.m_cType = UIA_ButtonControlTypeId;

        RunOnUIThread([&]()
        {
            stackPanel =  ref new xaml_controls::StackPanel;
            button = ref new CustomButton(test);

            xaml_automation::AutomationProperties::SetName(button, ref new Platform::String(uiaInfoTarget.m_Name));

            stackPanel->Children->Append(button);
            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            VerifyClient(test, uiaInfoTarget);
        });
    }

    void HeadingLevelIntegrationTests::VerifyClient(TestCase test, const Automation::AutomationClient::UIAElementInfo& uiaInfoTarget)
    {
        auto automationClientManagerTarget = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfoTarget);
        wrl::ComPtr<IUIAutomationElement> uiAutomationElementTarget;
        automationClientManagerTarget->GetCurrentUIAutomationElement(&uiAutomationElementTarget);
        WEX::Common::Throw::IfNull(uiAutomationElementTarget.Get());

        wrl::ComPtr<IUIAutomationElement8> uiAutomationElement8Target;
        VERIFY_SUCCEEDED(uiAutomationElementTarget.Get()->QueryInterface(__uuidof(IUIAutomationElement8), &uiAutomationElement8Target));

        HEADINGLEVELID headingLevel = 0;
        VERIFY_SUCCEEDED(uiAutomationElement8Target->get_CurrentHeadingLevel(&headingLevel));

        if (g_TestData[test].supplyHeadingLevel)
        {
            LOG_OUTPUT(L"HeadingLevel: %d", headingLevel);
            VERIFY_ARE_EQUAL(headingLevel, GetHeadingLevelIDFromAutomationHeading(g_TestData[test].typedHeadingLevel));
        }
        else
        {
            LOG_OUTPUT(L"HeadingLevel: %d", headingLevel);
            VERIFY_ARE_EQUAL(headingLevel, GetHeadingLevelIDFromAutomationHeading(g_TestData[test].typedHeadingLevel));
        }
    }

    /*static*/ xaml_automation_peers::AutomationHeadingLevel HeadingLevelIntegrationTests::GetHeadingLevelCoreImpl(TestCase test)
    {
        if (g_TestData[test].supplyHeadingLevel)
        {
            return g_TestData[test].typedHeadingLevel;
        }

        return xaml_automation_peers::AutomationHeadingLevel::None;
    }

    /* static */ HEADINGLEVELID HeadingLevelIntegrationTests::GetHeadingLevelIDFromAutomationHeading(xaml_automation_peers::AutomationHeadingLevel level)
    {
        switch (level)
        {
        case xaml_automation_peers::AutomationHeadingLevel::None:
            return HeadingLevel_None;
        case xaml_automation_peers::AutomationHeadingLevel::Level1:
            return HeadingLevel1;
        case xaml_automation_peers::AutomationHeadingLevel::Level2:
            return HeadingLevel2;
        case xaml_automation_peers::AutomationHeadingLevel::Level3:
            return HeadingLevel3;
        case xaml_automation_peers::AutomationHeadingLevel::Level4:
            return HeadingLevel4;
        case xaml_automation_peers::AutomationHeadingLevel::Level5:
            return HeadingLevel5;
        case xaml_automation_peers::AutomationHeadingLevel::Level6:
            return HeadingLevel6;
        case xaml_automation_peers::AutomationHeadingLevel::Level7:
            return HeadingLevel7;
        case xaml_automation_peers::AutomationHeadingLevel::Level8:
            return HeadingLevel8;
        case xaml_automation_peers::AutomationHeadingLevel::Level9:
            return HeadingLevel9;
        }

        VERIFY_IS_TRUE(false, L"Unexpected heading level returned from provider");
        return  HeadingLevel_None;
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Automation::AutomationPeer
