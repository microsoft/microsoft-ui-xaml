// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <AutomationClient\AutomationClientManager.h>
#include <XamlMetadataProviderOverrider.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    class HeadingLevelIntegrationTests : public WEX::TestClass<HeadingLevelIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(HeadingLevelIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") //DCPP: Crash in Microsoft.UI.Input.dll!UIAutomationIslandForwarder::EnsureAutomationHostProvider(HWND__ * hwnd)
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyHeadingLevelNone)
            TEST_METHOD_PROPERTY(L"Description", L"Validate the case where UIA asks for HeadingLevel on an element with HeadingLevel='0'")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAllHeadingLevels)
            TEST_METHOD_PROPERTY(L"Description", L"Validate the case where UIA asks for HeadingLevel on an element with HeadingLevel='<n>' for n = {1...9}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUnsetHeadingLevel)
            TEST_METHOD_PROPERTY(L"Description", L"Validate the case where UIA asks for HeadingLevel on an element not providing a value for HeadingLevel")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContentPresenterForwardsHeadingLevelToDefaultTextBlock)
            TEST_METHOD_PROPERTY(L"Description", L"Validate that HeadingLevel set on a ContentPresenter reaches the TextBlock it creates for string content, including later changes")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContentPresenterDoesNotForwardHeadingLevelToAppTemplateTextBlock)
            TEST_METHOD_PROPERTY(L"Description", L"Validate that a ContentPresenter's HeadingLevel never reaches a TextBlock from an app ContentTemplate, also while that ContentTemplate is being cleared")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClearingPresenterHeadingRestoresImplicitTextBlockStyle)
            TEST_METHOD_PROPERTY(L"Description", L"Validate that temporarily setting HeadingLevel on a ContentPresenter does not permanently override its generated TextBlock's implicit style")
        END_TEST_METHOD()

    private:
        enum TestCase
        {
            HeadingLevelNone = 0,
            HeadingLevel_1,
            HeadingLevel_2,
            HeadingLevel_3,
            HeadingLevel_4,
            HeadingLevel_5,
            HeadingLevel_6,
            HeadingLevel_7,
            HeadingLevel_8,
            HeadingLevel_9,
            HeadingLevelNotSet,
        };

        ref class CustomButtonAP sealed : public xaml_automation_peers::ButtonAutomationPeer
        {
        public:
            CustomButtonAP(xaml_controls::Button^ owner, int tc) :
                xaml_automation_peers::ButtonAutomationPeer(owner),
                m_tc((TestCase)tc)
            {}

        protected:
            Microsoft::UI::Xaml::Automation::Peers::AutomationHeadingLevel GetHeadingLevelCore() override
            {
                return GetHeadingLevelCoreImpl(m_tc);
            }

        private:
            TestCase m_tc;
        };

        ref class CustomButton sealed : public xaml_controls::Button
        {
        public:
            CustomButton(int tc) :
                m_tc((TestCase)tc)
            {}

        protected:
            xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
            {
                if (m_ap == nullptr)
                {
                    m_ap = ref new CustomButtonAP(this, m_tc);
                }
                return m_ap;
            }

        private:
            CustomButtonAP^ m_ap;
            TestCase m_tc;
        };

        // Changes the container's HeadingLevel from inside SelectTemplate, then picks the default template.
        [wf::Metadata::WebHostHidden]
        ref class HeadingLevelChangingSelector sealed : public xaml_controls::DataTemplateSelector
        {
        public:
            xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
            {
                return nullptr;
            }

            xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item, xaml::DependencyObject^ container) override
            {
                if (container != nullptr)
                {
                    xaml_automation::AutomationProperties::SetHeadingLevel(container, xaml_automation_peers::AutomationHeadingLevel::Level5);
                }
                return nullptr;
            }
        };

        void VerifyAutomationPropertiesMarkup(TestCase test);
        void VerifyAutomationPropertiesCodebehind(TestCase test);
        void VerifyAutomationPeer(TestCase test);
        void VerifyClient(TestCase test, const Automation::AutomationClient::UIAElementInfo& uiaInfoTarget);
        void ExecuteScenarios(TestCase tc);


        static HEADINGLEVELID GetHeadingLevelIDFromAutomationHeading(xaml_automation_peers::AutomationHeadingLevel level);
        static xaml_automation_peers::AutomationHeadingLevel GetHeadingLevelCoreImpl(TestCase test);
    };

} } } } } }
