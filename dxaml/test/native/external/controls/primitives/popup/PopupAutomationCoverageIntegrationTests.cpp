// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PopupAutomationCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <AutomationClient\AutomationClientManager.h>
#include <UIAutomationHelper.h>
#include <ControlHelper.h>
#include <PopupsAndMenusTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Popup {

    namespace
    {
        const wchar_t c_lowerPopupName[] = L"Lower light-dismiss popup";
        const wchar_t c_topPopupName[] = L"Topmost light-dismiss popup";

        struct LightDismissScene
        {
            xaml_primitives::Popup^ lowerPopup = nullptr;
            xaml_primitives::Popup^ topPopup = nullptr;
            xaml_controls::Border^ topChild = nullptr;
            std::shared_ptr<int> lowerClosedCount = std::make_shared<int>(0);
            std::shared_ptr<int> topClosedCount = std::make_shared<int>(0);
        };

        // Opens two named light-dismiss popups (the second one is topmost) and counts their Closed events.
        template <typename TClosedRegistration>
        void OpenTwoLightDismissPopups(LightDismissScene& scene, TClosedRegistration& lowerClosed, TClosedRegistration& topClosed)
        {
            xaml_controls::Grid^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::Grid();
                root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                scene.lowerPopup = ref new xaml_primitives::Popup();
                scene.lowerPopup->XamlRoot = root->XamlRoot;
                scene.lowerPopup->IsLightDismissEnabled = true;
                scene.lowerPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(150, 80, mu::Colors::Red);
                xaml_automation::AutomationProperties::SetName(scene.lowerPopup, ref new Platform::String(c_lowerPopupName));

                scene.topPopup = ref new xaml_primitives::Popup();
                scene.topPopup->XamlRoot = root->XamlRoot;
                scene.topPopup->IsLightDismissEnabled = true;
                scene.topPopup->HorizontalOffset = 200;
                scene.topChild = PopupsAndMenusTestHelpers::CreateBorder(120, 60, mu::Colors::Blue);
                scene.topPopup->Child = scene.topChild;
                xaml_automation::AutomationProperties::SetName(scene.topPopup, ref new Platform::String(c_topPopupName));

                auto lowerCount = scene.lowerClosedCount;
                auto topCount = scene.topClosedCount;
                lowerClosed.Attach(scene.lowerPopup, ref new wf::EventHandler<Platform::Object^>([lowerCount](Platform::Object^, Platform::Object^) { ++(*lowerCount); }));
                topClosed.Attach(scene.topPopup, ref new wf::EventHandler<Platform::Object^>([topCount](Platform::Object^, Platform::Object^) { ++(*topCount); }));

                scene.lowerPopup->IsOpen = true;
                scene.topPopup->IsOpen = true;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool PopupAutomationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PopupAutomationCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PopupAutomationCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PopupAutomationCoverageIntegrationTests::VerifyPopupPeerWindowProviderTracksIsOpen()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        xaml_automation::Provider::IWindowProvider^ windowProvider = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([&popup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ popup }); });

        RunOnUIThread([&]()
        {
            popup = ref new xaml_primitives::Popup();
            popup->XamlRoot = root->XamlRoot;
            popup->Child = PopupsAndMenusTestHelpers::CreateBorder(100, 50, mu::Colors::Red);
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(popup);
            VERIFY_IS_NOT_NULL(peer);
            windowProvider = dynamic_cast<xaml_automation::Provider::IWindowProvider^>(peer);
            VERIFY_IS_NOT_NULL(windowProvider);

            LOG_OUTPUT(L"While the popup is open, it is modal and topmost, and its interaction state is Running.");
            VERIFY_IS_TRUE(popup->IsOpen);
            VERIFY_IS_TRUE(windowProvider->IsModal);
            VERIFY_IS_TRUE(windowProvider->IsTopmost);
            VERIFY_ARE_EQUAL(xaml_automation::WindowInteractionState::Running, windowProvider->InteractionState);

            LOG_OUTPUT(L"A popup window can never be maximized or minimized and stays in the Normal visual state.");
            VERIFY_IS_FALSE(windowProvider->Maximizable);
            VERIFY_IS_FALSE(windowProvider->Minimizable);
            VERIFY_ARE_EQUAL(xaml_automation::WindowVisualState::Normal, windowProvider->VisualState);
            windowProvider->SetVisualState(xaml_automation::WindowVisualState::Maximized);
            VERIFY_ARE_EQUAL(xaml_automation::WindowVisualState::Normal, windowProvider->VisualState);
            windowProvider->SetVisualState(xaml_automation::WindowVisualState::Minimized);
            VERIFY_ARE_EQUAL(xaml_automation::WindowVisualState::Normal, windowProvider->VisualState);
            // The result of WaitForInputIdle is not asserted: the popup peer does not define it.
            windowProvider->WaitForInputIdle(10);
            VERIFY_IS_TRUE(popup->IsOpen);

            LOG_OUTPUT(L"The peer offers no Invoke pattern; it reports its window provider through GetIids.");
            VERIFY_IS_NULL(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(peer, __uuidof(xaml_automation::Provider::IWindowProvider^));
            PopupsAndMenusTestHelpers::VerifyItemStatusRoundTripsOnPeer(peer);

            popup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Once the popup is closed, it is neither modal nor topmost, and its interaction state is Closing.");
            VERIFY_IS_FALSE(popup->IsOpen);
            VERIFY_IS_FALSE(windowProvider->IsModal);
            VERIFY_IS_FALSE(windowProvider->IsTopmost);
            VERIFY_ARE_EQUAL(xaml_automation::WindowInteractionState::Closing, windowProvider->InteractionState);
            VERIFY_IS_FALSE(windowProvider->Maximizable);
            VERIFY_IS_FALSE(windowProvider->Minimizable);
            VERIFY_ARE_EQUAL(xaml_automation::WindowVisualState::Normal, windowProvider->VisualState);

            LOG_OUTPUT(L"Reopening reports Running again.");
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(windowProvider->IsModal);
            VERIFY_IS_TRUE(windowProvider->IsTopmost);
            VERIFY_ARE_EQUAL(xaml_automation::WindowInteractionState::Running, windowProvider->InteractionState);
            windowProvider = nullptr;
            peer = nullptr;
        });
    }

    void PopupAutomationCoverageIntegrationTests::VerifyPopupRootPeerInvokeClosesTopmostLightDismissPopup()
    {
        TestCleanupWrapper cleanup;

        LightDismissScene scene;
        auto lowerClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto topClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        OpenTwoLightDismissPopups(scene, lowerClosed, topClosed);
        auto closeOnExit = wil::scope_exit([&scene]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ scene.topPopup, scene.lowerPopup }); });

        xaml_automation_peers::AutomationPeer^ popupRootPeer = nullptr;
        xaml_automation::Provider::IInvokeProvider^ invokeProvider = nullptr;

        RunOnUIThread([&]()
        {
            // The open popup's child is parented to the popup root.
            auto popupRoot = dynamic_cast<xaml::UIElement^>(xaml_media::VisualTreeHelper::GetParent(scene.topChild));
            VERIFY_IS_NOT_NULL(popupRoot);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(popupRoot, xaml_media::VisualTreeHelper::GetParent(scene.lowerPopup->Child)));

            popupRootPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(popupRoot);
            VERIFY_IS_NOT_NULL(popupRootPeer);
            VERIFY_IS_TRUE(popupRootPeer->IsContentElement());
            VERIFY_IS_TRUE(popupRootPeer->IsControlElement());

            LOG_OUTPUT(L"The light-dismiss element offers Invoke, implemented by the peer itself, and no other pattern.");
            auto invokePattern = popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke);
            VERIFY_IS_NOT_NULL(invokePattern);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(invokePattern, popupRootPeer));
            invokeProvider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(invokePattern);
            VERIFY_IS_NOT_NULL(invokeProvider);
            VERIFY_IS_NULL(popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Value));
            VERIFY_IS_NULL(popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Window));
            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(popupRootPeer, __uuidof(xaml_automation::Provider::IInvokeProvider^));
            PopupsAndMenusTestHelpers::VerifyItemStatusRoundTripsOnPeer(popupRootPeer);

            LOG_OUTPUT(L"Invoke closes only the topmost light-dismiss popup.");
            invokeProvider->Invoke();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.topPopup->IsOpen);
            VERIFY_IS_TRUE(scene.lowerPopup->IsOpen);
            VERIFY_ARE_EQUAL(1, *scene.topClosedCount);
            VERIFY_ARE_EQUAL(0, *scene.lowerClosedCount);

            LOG_OUTPUT(L"The next Invoke closes the remaining light-dismiss popup.");
            invokeProvider->Invoke();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.lowerPopup->IsOpen);
            VERIFY_ARE_EQUAL(1, *scene.topClosedCount);
            VERIFY_ARE_EQUAL(1, *scene.lowerClosedCount);

            LOG_OUTPUT(L"With no light-dismiss popup open, the peer no longer offers Invoke.");
            VERIFY_IS_NULL(popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            invokeProvider = nullptr;
            popupRootPeer = nullptr;
        });
    }

    void PopupAutomationCoverageIntegrationTests::VerifyLightDismissElementFlowsToTopmostPopup()
    {
        TestCleanupWrapper cleanup;

        LightDismissScene scene;
        auto lowerClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto topClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        OpenTwoLightDismissPopups(scene, lowerClosed, topClosed);
        auto closeOnExit = wil::scope_exit([&scene]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ scene.topPopup, scene.lowerPopup }); });

        bool foundLightDismissElement = false;
        int flowsToLength = -1;
        int flowsFromLength = -1;
        std::wstring flowsToName;
        std::wstring flowsFromName;
        HRESULT invokeResult = E_PENDING;

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo info{};
            info.m_AutomationID = L"Light Dismiss";
            auto manager = Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoId(info);
            wrl::ComPtr<IUIAutomationElement> element;
            manager->GetCurrentUIAutomationElement(&element);
            if (!element)
            {
                return;
            }
            foundLightDismissElement = true;

            auto readFirstName = [](IUIAutomationElementArray* elements, int* length, std::wstring* name)
            {
                if (!elements || FAILED(elements->get_Length(length)) || *length < 1)
                {
                    return;
                }
                wrl::ComPtr<IUIAutomationElement> first;
                BSTR firstName = nullptr;
                if (SUCCEEDED(elements->GetElement(0, &first)) && SUCCEEDED(first->get_CurrentName(&firstName)) && firstName)
                {
                    *name = firstName;
                    SysFreeString(firstName);
                }
            };

            wrl::ComPtr<IUIAutomationElementArray> flowsTo;
            if (SUCCEEDED(element->get_CurrentFlowsTo(&flowsTo)))
            {
                readFirstName(flowsTo.Get(), &flowsToLength, &flowsToName);
            }

            wrl::ComPtr<IUIAutomationElement2> element2;
            wrl::ComPtr<IUIAutomationElementArray> flowsFrom;
            if (SUCCEEDED(element.As(&element2)) && SUCCEEDED(element2->get_CurrentFlowsFrom(&flowsFrom)))
            {
                readFirstName(flowsFrom.Get(), &flowsFromLength, &flowsFromName);
            }

            wrl::ComPtr<IUIAutomationInvokePattern> invokePattern;
            if (SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invokePattern))) && invokePattern)
            {
                invokeResult = invokePattern->Invoke();
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"FlowsTo: %d element(s), first \"%s\"; FlowsFrom: %d element(s), first \"%s\"; Invoke 0x%08x",
            flowsToLength, flowsToName.c_str(), flowsFromLength, flowsFromName.c_str(), invokeResult);
        VERIFY_IS_TRUE(foundLightDismissElement);
        VERIFY_ARE_EQUAL(1, flowsToLength);
        VERIFY_ARE_EQUAL(std::wstring(c_topPopupName), flowsToName);
        VERIFY_ARE_EQUAL(1, flowsFromLength);
        VERIFY_ARE_EQUAL(std::wstring(c_topPopupName), flowsFromName);
        VERIFY_ARE_EQUAL(S_OK, invokeResult);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Invoking the light-dismiss element closed the topmost popup only.");
            VERIFY_IS_FALSE(scene.topPopup->IsOpen);
            VERIFY_IS_TRUE(scene.lowerPopup->IsOpen);
            VERIFY_ARE_EQUAL(1, *scene.topClosedCount);
            VERIFY_ARE_EQUAL(0, *scene.lowerClosedCount);
        });
    }

} } } } } } }
