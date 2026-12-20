// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SliderAutomationIntegrationTests.h"

#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>
#include <generic\RangeBaseTests.h>

#include <ControlHelper.h>
#include <TreeHelper.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Slider {

    bool SliderAutomationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SliderAutomationIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SliderAutomationIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //

    void SliderAutomationIntegrationTests::VerifyDefaultAutomationName()
    {
        TestCleanupWrapper cleanup;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"sliderAutoName";

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" >
                        <Slider x:Name="slider" AutomationProperties.Name="sliderAutoName" Header="sliderAutoNameHeader"/>
                        <Slider x:Name="sliderWithHeader" Header="sliderWithHeader" />
                        <Slider x:Name="sliderWithNoName" />
                    </StackPanel>)"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spSliderWithName;
            wrl::ComPtr<IUIAutomationElement> spSliderWithHeader;
            wrl::ComPtr<IUIAutomationElement> spSliderWithNoName;
            wrl::ComPtr<IUIAutomationTreeWalker> spUIAutomationTreeWalker;
            wrl::ComPtr<IUIAutomationCondition> spUIAutomationTrueCondition;
            wrl::ComPtr<IUIAutomation> spUIAutomation;
            Common::AutoVariant autoVar;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spSliderWithName);

            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTrueCondition(&spUIAutomationTrueCondition), L"ListBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed in creating True PropertyCondition.");
            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTreeWalker(spUIAutomationTrueCondition.Get(), &spUIAutomationTreeWalker), L"ListBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed in creating TreeWalker.");

            LOG_OUTPUT(L"Verifying UIA Client side node for SliderWithName exists.");
            VERIFY_IS_NOT_NULL(spSliderWithName);

            LOG_OUTPUT(L"Verifying UIA Name property from Client side node for spSliderWithName.");
            spSliderWithName->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(uiaInfo.m_Name, (autoVar.Storage())->bstrVal));

            LOG_OUTPUT(L"Navigate to the second slider.");
            spUIAutomationTreeWalker->GetNextSiblingElement(spSliderWithName.Get(), &spSliderWithHeader);
            VERIFY_IS_NOT_NULL(spSliderWithHeader);
            LOG_OUTPUT(L"Verifying UIA Name property from Client side node for spSliderWithHeader.");
            spSliderWithHeader->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(L"sliderWithHeader", (autoVar.Storage())->bstrVal));

            LOG_OUTPUT(L"Navigate to the third slider.");
            spUIAutomationTreeWalker->GetNextSiblingElement(spSliderWithHeader.Get(), &spSliderWithNoName);
            VERIFY_IS_NOT_NULL(spSliderWithNoName);
            LOG_OUTPUT(L"Verifying UIA Name property from Client side node for spSliderWithNoName.");
            spSliderWithNoName->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
            VERIFY_IS_TRUE(!wcscmp(L"", (autoVar.Storage())->bstrVal));
        });
    }

    void SliderAutomationIntegrationTests::SetupAutomateSlider(xaml_controls::Slider^* slider)
    {
        xaml_controls::Slider^ NewSliderElement = nullptr;
        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" >
                        <Slider x:Name="slider" AutomationProperties.Name="slider" />
                    </StackPanel>)"));

            NewSliderElement = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();
        *slider = NewSliderElement;
    }


    void SliderAutomationIntegrationTests::VerifyValuePropertyChangedEventIsRaised()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;

        auto valuePropertyChangedEvent = std::make_shared<Event>();
        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> spAutomationPropertyChangedEventHandler;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"slider";

        SetupAutomateSlider(&slider);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            const std::array<PROPERTYID, 1> propertyIds = { UIA_RangeValueValuePropertyId };
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationPropertyChangedEventHandler.Attach(new AutomationClient::AutomationPropertyChangedHandler<1>(spAutomationClientManager, valuePropertyChangedEvent, TreeScope_Subtree, propertyIds));
            spAutomationPropertyChangedEventHandler->AttachEventHandler();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            slider->Value = 40;
        });
        TestServices::WindowHelper->WaitForIdle();

        valuePropertyChangedEvent->WaitForDefault();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            spAutomationPropertyChangedEventHandler->RemoveEventHandler();
        });
    }

    void SliderAutomationIntegrationTests::VerifyValuePropertyChangedEventIsRaisedMultipleTimes()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;

        auto valuePropertyChangedEvent = std::make_shared<Event>();
        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> spAutomationPropertyChangedEventHandler;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"slider";

        SetupAutomateSlider(&slider);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            const std::array<PROPERTYID, 1> propertyIds = { UIA_RangeValueValuePropertyId };
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationPropertyChangedEventHandler.Attach(new AutomationClient::AutomationPropertyChangedHandler<1>(spAutomationClientManager, valuePropertyChangedEvent, TreeScope_Subtree, propertyIds));
            spAutomationPropertyChangedEventHandler->AttachEventHandler();
        });
        TestServices::WindowHelper->WaitForIdle();

        // N.B. We expect the number of property change notifications from UIA is double the actual
        //      number of changes, when we register listeners directly on this background thread. 
        //      This is due to a long standing UIA bug, where notifications are doubled for in-proc 
        //      listeners off the UI thread.
        constexpr int ChangeCount = 20;
        int expectedNotificationCount = 
            UIAutomationHelper::DoesInProcClientRunOnBackgroundThread() ? ChangeCount * 2 : ChangeCount;

        valuePropertyChangedEvent->Reset();
        RunOnUIThread([&]()
        {
            for (int i = 0; i < ChangeCount; i++)
            {
                slider->Value = i + 1;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        valuePropertyChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(expectedNotificationCount, valuePropertyChangedEvent->TimesFired());

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            spAutomationPropertyChangedEventHandler->RemoveEventHandler();
        });
    }

    void SliderAutomationIntegrationTests::VerifyValuePropertyChangedEventCoalescingonMTC()
    {
        // TODO: Convert ME tests to MPE.
#if false
        TestCleanupWrapper cleanup;

        MediaElement^ testMediaElement = nullptr;
        xaml_controls::Slider^ slider = nullptr;

        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> spAutomationPropertyChangedEventHandler;
        auto valuePropertyChangedEvent = std::make_shared<Event>();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"Seek";

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" >
                        <MediaElement x:Name="testMediaElement" AreTransportControlsEnabled="true" />
                    </StackPanel>)"));

            testMediaElement = safe_cast<xaml_controls::MediaElement^>(rootPanel->FindName(L"testMediaElement"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto testMediaTransportControls = testMediaElement->TransportControls;
            LOG_OUTPUT(L"Verfiy for Seek Progressbar visibility by default");
            slider = safe_cast<xaml_controls::Slider^>(TreeHelper::GetVisualChildByName(testMediaElement, L"ProgressSlider"));
            VERIFY_IS_NOT_NULL(slider);
            VERIFY_IS_TRUE(slider->Visibility == xaml::Visibility::Visible);
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            const std::array<PROPERTYID, 1> propertyIds = { UIA_RangeValueValuePropertyId };
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationPropertyChangedEventHandler.Attach(new AutomationClient::AutomationPropertyChangedHandler<1>(spAutomationClientManager, valuePropertyChangedEvent, TreeScope_Subtree, propertyIds));
            spAutomationPropertyChangedEventHandler->AttachEventHandler();
        });
        TestServices::WindowHelper->WaitForIdle();

        valuePropertyChangedEvent->Reset();
        RunOnUIThread([&]()
        {
            for (int i = 1; i < 20; i++)
            {
                slider->Value = i;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        valuePropertyChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(1, valuePropertyChangedEvent->TimesFired());

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            spAutomationPropertyChangedEventHandler->RemoveEventHandler();
        });
#endif
    }

    void SliderAutomationIntegrationTests::VerifyValuePropertyChangedEventReportsEverySeekOnMTC()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::MediaPlayerElement^ mediaPlayerElement = nullptr;
        xaml_controls::Slider^ slider = nullptr;

        auto valuePropertyChangedEvent = std::make_shared<Event>();
        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> spAutomationPropertyChangedEventHandler;

        // UIA keeps a registered handler attached until it is removed. If the test fails before the explicit removal at
        // the end, remove it here, before TestCleanupWrapper and ShutdownXaml run. RemoveEventHandler is a no-op when the
        // handler is not attached (the attach failed, or the explicit removal already ran).
        auto removeHandler = wil::scope_exit([&]()
        {
            if (spAutomationPropertyChangedEventHandler)
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                    {
                        spAutomationPropertyChangedEventHandler->RemoveEventHandler();
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Removing the UIA property-changed handler after a test failure failed.");
                }
            }
        });

        // The seek slider's automation name is localized, so the test finds it by an AutomationId it assigns.
        Automation::AutomationClient::UIAElementInfo uiaInfo = {};
        uiaInfo.m_AutomationID = L"SeekBurstTestProgressSlider";

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 400));

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <MediaPlayerElement x:Name="mediaPlayerElement" AreTransportControlsEnabled="True" />
                    </Grid>)"));

            mediaPlayerElement = safe_cast<xaml_controls::MediaPlayerElement^>(rootPanel->FindName(L"mediaPlayerElement"));
            VERIFY_IS_NOT_NULL(mediaPlayerElement->TransportControls);

            // Keep the control panel shown, so the seek slider stays in the automation tree for the whole test.
            mediaPlayerElement->TransportControls->ShowAndHideAutomatically = false;
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The transport controls' seek slider is visible and has no media position to report.");
            slider = dynamic_cast<xaml_controls::Slider^>(TreeHelper::GetVisualChildByName(mediaPlayerElement, L"ProgressSlider"));
            VERIFY_IS_NOT_NULL(slider);
            if (slider)
            {
                VERIFY_IS_TRUE(slider->Visibility == xaml::Visibility::Visible);
                VERIFY_ARE_EQUAL(0.0, slider->Value);
                xaml_automation::AutomationProperties::SetAutomationId(slider, ref new Platform::String(uiaInfo.m_AutomationID));
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        if (!slider)
        {
            return;
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            const std::array<PROPERTYID, 1> propertyIds = { UIA_RangeValueValuePropertyId };
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoId(uiaInfo);
            spAutomationPropertyChangedEventHandler.Attach(new AutomationClient::AutomationPropertyChangedHandler<1>(spAutomationClientManager, valuePropertyChangedEvent, TreeScope_Subtree, propertyIds));
            spAutomationPropertyChangedEventHandler->AttachEventHandler();
        });
        TestServices::WindowHelper->WaitForIdle();

        // The transport controls throttle their seek slider's RangeValue.Value notifications only for the position updates
        // they make while media plays. A change of the slider's Value is a seek, and screen readers must hear every seek, so
        // each change of a quick burst is reported, as for a plain Slider (VerifyValuePropertyChangedEventIsRaisedMultipleTimes).
        // As in that test, an in-proc UIA client on a background thread receives each notification twice.
        constexpr int ChangeCount = 20;
        const int expectedNotificationCount =
            UIAutomationHelper::DoesInProcClientRunOnBackgroundThread() ? ChangeCount * 2 : ChangeCount;

        valuePropertyChangedEvent->Reset();
        RunOnUIThread([&]()
        {
            for (int i = 0; i < ChangeCount; i++)
            {
                slider->Value = i + 1;
            }
            VERIFY_ARE_EQUAL(static_cast<double>(ChangeCount), slider->Value);
        });
        TestServices::WindowHelper->WaitForIdle();

        // UIA delivers the notifications on a background thread. Each one sets the auto-reset event, so wait on it until
        // every expected notification has been counted, bounded by the event's timeout.
        const auto deadline = std::chrono::steady_clock::now() + valuePropertyChangedEvent->Timeout;
        while (valuePropertyChangedEvent->TimesFired() < expectedNotificationCount)
        {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            if (remaining.count() <= 0 || !valuePropertyChangedEvent->WaitForNoThrow(remaining))
            {
                break;
            }
        }
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(expectedNotificationCount, valuePropertyChangedEvent->TimesFired());

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            spAutomationPropertyChangedEventHandler->RemoveEventHandler();
        });
    }

    void SliderAutomationIntegrationTests::VerifyPeerOrientationAndClickablePointOfSlider()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        SetupAutomateSlider(&slider);

        std::vector<xaml_automation_peers::AutomationOrientation> orientations;
        std::vector<wf::Point> clickablePoints;
        bool isSliderPeer = false;

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(slider);
            isSliderPeer = dynamic_cast<xaml_automation_peers::SliderAutomationPeer^>(peer) != nullptr;

            // The peer reads the Slider's Orientation on every call, so it follows later Orientation changes.
            const xaml_controls::Orientation sequence[] = {
                xaml_controls::Orientation::Horizontal,
                xaml_controls::Orientation::Vertical,
                xaml_controls::Orientation::Horizontal };
            for (auto orientation : sequence)
            {
                if (slider->Orientation != orientation)
                {
                    slider->Orientation = orientation;
                }
                orientations.push_back(peer->GetOrientation());
                clickablePoints.push_back(peer->GetClickablePoint());
            }
        });

        VERIFY_IS_TRUE(isSliderPeer);
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(orientations.size()));
        VERIFY_IS_TRUE(orientations[0] == xaml_automation_peers::AutomationOrientation::Horizontal);
        VERIFY_IS_TRUE(orientations[1] == xaml_automation_peers::AutomationOrientation::Vertical);
        VERIFY_IS_TRUE(orientations[2] == xaml_automation_peers::AutomationOrientation::Horizontal);

        // A click anywhere on a Slider moves its value, so the Slider peer reports that it has no clickable point:
        // (NaN, NaN), the UIA convention for "no clickable point", instead of the base peer's bounding-box center.
        for (const auto& point : clickablePoints)
        {
            LOG_OUTPUT(L"Clickable point: (%f, %f)", point.X, point.Y);
            VERIFY_IS_TRUE(std::isnan(point.X));
            VERIFY_IS_TRUE(std::isnan(point.Y));
        }
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Slider
