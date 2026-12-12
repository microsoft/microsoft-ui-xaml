// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <ItemAutomationPeerIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UiaCoverageTestHelpers.h>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

// windows.h maps GetClassName to GetClassNameW, which hides AutomationPeer::GetClassName.
#ifdef GetClassName
#undef GetClassName
#endif

namespace ItemPeerMocks
{
    // A data item that is never added to an ItemsControl.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ForeignItem sealed
    {
    };

    // Container peer that records ShowContextMenu and fails to provide the Invoke pattern.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class RecordingContainerPeer sealed : public xaml_automation_peers::FrameworkElementAutomationPeer
    {
    internal:
        RecordingContainerPeer(xaml::FrameworkElement^ owner) : xaml_automation_peers::FrameworkElementAutomationPeer(owner), m_showContextMenuCount(0), m_invokePatternRequests(0) {}

        int m_showContextMenuCount;
        int m_invokePatternRequests;

    protected:
        void ShowContextMenuCore() override
        {
            ++m_showContextMenuCount;
        }

        Platform::Object^ GetPatternCore(xaml_automation_peers::PatternInterface patternInterface) override
        {
            if (patternInterface == xaml_automation_peers::PatternInterface::Invoke)
            {
                ++m_invokePatternRequests;
                throw ref new Platform::COMException(E_FAIL);
            }
            return __super::GetPatternCore(patternInterface);
        }
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class RecordingContainer sealed : public xaml_controls::ContentControl
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new RecordingContainerPeer(this);
        }
    };

    // ItemsControl whose item containers have a RecordingContainerPeer.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class RecordingItemsControl sealed : public xaml_controls::ItemsControl
    {
    protected:
        xaml::DependencyObject^ GetContainerForItemOverride() override
        {
            return ref new RecordingContainer();
        }

        bool IsItemItsOwnContainerOverride(Platform::Object^ item) override
        {
            return dynamic_cast<RecordingContainer^>(item) != nullptr;
        }
    };
}

namespace
{
    const HRESULT c_elementNotAvailable = static_cast<HRESULT>(0x80040201); // UIA_E_ELEMENTNOTAVAILABLE

    // IIDs from the Microsoft.UI.Xaml metadata.
    const GUID c_iidIItemAutomationPeer = { 0xBE8A71BB, 0x3E36, 0x54D2, { 0x92, 0x0E, 0x60, 0x72, 0x2F, 0x1C, 0x62, 0xFF } };
    const GUID c_iidIItemAutomationPeerFactory = { 0xFFE08885, 0x14AC, 0x5859, { 0xB0, 0x31, 0x5F, 0x3A, 0x4C, 0x50, 0x4E, 0x6D } };
    const GUID c_iidIVirtualizedItemProvider = { 0x098F858A, 0x2E63, 0x5985, { 0xAB, 0x87, 0xF8, 0xEB, 0xDB, 0x1C, 0x57, 0x40 } };

    xaml_controls::ItemsControl^ CreateItemsControl()
    {
        auto itemsControl = ref new xaml_controls::ItemsControl();
        itemsControl->Items->Append(L"First");
        itemsControl->Items->Append(L"Second");
        return itemsControl;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    bool ItemAutomationPeerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemAutomationPeerIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemAutomationPeerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemAutomationPeerIntegrationTests::VerifyItemPeerWithoutContainerReportsElementNotAvailable()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { itemsControl = nullptr; });
        });

        RunOnUIThread([&]()
        {
            itemsControl = CreateItemsControl();
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // A plain ItemsControl creates no automation peer of its own, so the test creates its ItemsControlAutomationPeer.
            auto itemsControlPeer = ref new xaml_automation_peers::ItemsControlAutomationPeer(itemsControl);
            VERIFY_IS_NOT_NULL(itemsControlPeer);
            if (!itemsControlPeer)
            {
                return;
            }

            auto foreignItem = ref new ItemPeerMocks::ForeignItem();
            auto itemPeer = ref new xaml_automation_peers::ItemAutomationPeer(foreignItem, itemsControlPeer);
            VERIFY_IS_TRUE(AreSameObject(itemPeer->Item, foreignItem));
            VERIFY_IS_TRUE(AreSameObject(itemPeer->ItemsControlAutomationPeer, itemsControlPeer));

            LOG_OUTPUT(L"Control: an item of the ItemsControl has a container, so its peer answers through the container peer.");
            auto realItemPeer = ref new xaml_automation_peers::ItemAutomationPeer(itemsControl->Items->GetAt(0), itemsControlPeer);
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { realItemPeer->GetAcceleratorKey(); }));
            bool realItemEnabled = false;
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { realItemEnabled = realItemPeer->IsEnabled(); }));
            VERIFY_IS_TRUE(realItemEnabled);

            LOG_OUTPUT(L"The foreign item has no container: every member that needs it reports that the element is not available.");
            struct Call
            {
                const wchar_t* name;
                std::function<void()> call;
            };
            const Call calls[] =
            {
                { L"GetAcceleratorKey", [&]() { itemPeer->GetAcceleratorKey(); } },
                { L"GetAccessKey", [&]() { itemPeer->GetAccessKey(); } },
                { L"GetAutomationId", [&]() { itemPeer->GetAutomationId(); } },
                { L"GetBoundingRectangle", [&]() { itemPeer->GetBoundingRectangle(); } },
                { L"GetClassName", [&]() { itemPeer->GetClassName(); } },
                { L"GetClickablePoint", [&]() { itemPeer->GetClickablePoint(); } },
                { L"GetHelpText", [&]() { itemPeer->GetHelpText(); } },
                { L"GetItemStatus", [&]() { itemPeer->GetItemStatus(); } },
                { L"GetItemType", [&]() { itemPeer->GetItemType(); } },
                { L"GetLabeledBy", [&]() { itemPeer->GetLabeledBy(); } },
                { L"GetLocalizedControlType", [&]() { itemPeer->GetLocalizedControlType(); } },
                { L"GetOrientation", [&]() { itemPeer->GetOrientation(); } },
                { L"GetLiveSetting", [&]() { itemPeer->GetLiveSetting(); } },
                { L"GetControlledPeers", [&]() { itemPeer->GetControlledPeers(); } },
                { L"IsContentElement", [&]() { itemPeer->IsContentElement(); } },
                { L"IsControlElement", [&]() { itemPeer->IsControlElement(); } },
                { L"IsEnabled", [&]() { itemPeer->IsEnabled(); } },
                { L"IsKeyboardFocusable", [&]() { itemPeer->IsKeyboardFocusable(); } },
                { L"IsPassword", [&]() { itemPeer->IsPassword(); } },
                { L"IsRequiredForForm", [&]() { itemPeer->IsRequiredForForm(); } },
                { L"GetElementFromPoint", [&]() { itemPeer->GetElementFromPoint(::Windows::Foundation::Point(1, 1)); } },
                { L"GetFocusedElement", [&]() { itemPeer->GetFocusedElement(); } },
            };
            for (const auto& call : calls)
            {
                const HRESULT result = CaptureHResult(call.call);
                LOG_OUTPUT(L"%s returned 0x%08x.", call.name, static_cast<unsigned int>(result));
                VERIFY_ARE_EQUAL(c_elementNotAvailable, result);
            }

            LOG_OUTPUT(L"Members with a natural answer for an item without a container return it instead.");
            VERIFY_IS_NULL(itemPeer->GetChildren());
            VERIFY_IS_FALSE(itemPeer->HasKeyboardFocus());
            VERIFY_IS_TRUE(itemPeer->IsOffscreen());
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { itemPeer->ShowContextMenu(); }));
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { itemPeer->SetFocus(); }));
        });
    }

    void ItemAutomationPeerIntegrationTests::VerifyItemPeerVirtualizedItemPatternRealizeAndInterfaces()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { itemsControl = nullptr; });
        });

        RunOnUIThread([&]()
        {
            itemsControl = CreateItemsControl();
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // A plain ItemsControl creates no automation peer of its own, so the test creates its ItemsControlAutomationPeer.
            auto itemsControlPeer = ref new xaml_automation_peers::ItemsControlAutomationPeer(itemsControl);
            VERIFY_IS_NOT_NULL(itemsControlPeer);
            if (!itemsControlPeer)
            {
                return;
            }

            std::vector<Platform::Object^> items;
            items.push_back(ref new ItemPeerMocks::ForeignItem());
            items.push_back(itemsControl->Items->GetAt(1));
            for (auto item : items)
            {
                auto itemPeer = ref new xaml_automation_peers::ItemAutomationPeer(item, itemsControlPeer);

                LOG_OUTPUT(L"The peer itself is its VirtualizedItem pattern, and Realize can be called repeatedly.");
                auto pattern = itemPeer->GetPattern(xaml_automation_peers::PatternInterface::VirtualizedItem);
                VERIFY_IS_TRUE(AreSameObject(pattern, itemPeer));
                auto virtualizedItem = dynamic_cast<xaml_automation::Provider::IVirtualizedItemProvider^>(pattern);
                VERIFY_IS_NOT_NULL(virtualizedItem);
                if (virtualizedItem)
                {
                    VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { virtualizedItem->Realize(); }));
                    VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { virtualizedItem->Realize(); }));
                }
                VERIFY_IS_TRUE(AreSameObject(itemPeer->Item, item));

                LOG_OUTPUT(L"The peer reports its runtime class and its public interfaces.");
                auto inspectable = reinterpret_cast<IInspectable*>(itemPeer);
                HSTRING className = nullptr;
                VERIFY_SUCCEEDED(inspectable->GetRuntimeClassName(&className));
                const std::wstring name(::WindowsGetStringRawBuffer(className, nullptr));
                ::WindowsDeleteString(className);
                VerifyTextEquals(L"Microsoft.UI.Xaml.Automation.Peers.ItemAutomationPeer", name);
                const auto iids = GetQueryableIids(inspectable);
                VERIFY_IS_TRUE(ContainsIid(iids, c_iidIItemAutomationPeer));
                VERIFY_IS_TRUE(ContainsIid(iids, c_iidIVirtualizedItemProvider));

                LOG_OUTPUT(L"Attached automation properties can be stored on the peer like on any DependencyObject.");
                itemPeer->SetValue(xaml_automation::AutomationProperties::ItemStatusProperty, L"Pending");
                auto stored = dynamic_cast<Platform::String^>(itemPeer->GetValue(xaml_automation::AutomationProperties::ItemStatusProperty));
                VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Pending", stored));
                itemPeer->ClearValue(xaml_automation::AutomationProperties::ItemStatusProperty);
                auto cleared = dynamic_cast<Platform::String^>(itemPeer->GetValue(xaml_automation::AutomationProperties::ItemStatusProperty));
                VERIFY_IS_TRUE(cleared == nullptr || cleared->Length() == 0);
            }

            LOG_OUTPUT(L"The activation factory reports its public factory interface.");
            wrl::ComPtr<IActivationFactory> factory;
            VERIFY_SUCCEEDED(::RoGetActivationFactory(wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Automation.Peers.ItemAutomationPeer").Get(), IID_PPV_ARGS(&factory)));
            if (factory)
            {
                const auto factoryIids = GetQueryableIids(factory.Get());
                VERIFY_IS_TRUE(ContainsIid(factoryIids, c_iidIItemAutomationPeerFactory));
            }
        });
    }

    void ItemAutomationPeerIntegrationTests::VerifyItemPeerForwardsShowContextMenuAndPatternFallbackToContainerPeer()
    {
        TestCleanupWrapper cleanup;
        ItemPeerMocks::RecordingItemsControl^ itemsControl = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { itemsControl = nullptr; });
        });

        RunOnUIThread([&]()
        {
            itemsControl = ref new ItemPeerMocks::RecordingItemsControl();
            itemsControl->Items->Append(L"First");
            itemsControl->Items->Append(L"Second");
            // App-defined types cannot be the window content of the test host, so the ItemsControl is placed in a Grid.
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(itemsControl);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // A plain ItemsControl creates no automation peer of its own, so the test creates its ItemsControlAutomationPeer.
            auto itemsControlPeer = ref new xaml_automation_peers::ItemsControlAutomationPeer(itemsControl);
            auto container = dynamic_cast<ItemPeerMocks::RecordingContainer^>(itemsControl->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(itemsControlPeer);
            VERIFY_IS_NOT_NULL(container);
            if (!itemsControlPeer || !container)
            {
                return;
            }
            auto containerPeer = dynamic_cast<ItemPeerMocks::RecordingContainerPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(container));
            VERIFY_IS_NOT_NULL(containerPeer);
            if (!containerPeer)
            {
                return;
            }

            auto itemPeer = ref new xaml_automation_peers::ItemAutomationPeer(itemsControl->Items->GetAt(1), itemsControlPeer);

            LOG_OUTPUT(L"ShowContextMenu on the item peer is forwarded to its container's peer exactly once.");
            VERIFY_ARE_EQUAL(0, containerPeer->m_showContextMenuCount);
            itemPeer->ShowContextMenu();
            VERIFY_ARE_EQUAL(1, containerPeer->m_showContextMenuCount);

            LOG_OUTPUT(L"When the container peer fails to provide a pattern, the item peer falls back to its own and reports none.");
            Platform::Object^ invokePattern = nullptr;
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { invokePattern = itemPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke); }));
            VERIFY_IS_NULL(invokePattern);
            VERIFY_ARE_EQUAL(1, containerPeer->m_invokePatternRequests);

            LOG_OUTPUT(L"Other patterns still come from the item peer and its container as usual.");
            VERIFY_IS_TRUE(AreSameObject(itemPeer->GetPattern(xaml_automation_peers::PatternInterface::VirtualizedItem), itemPeer));
            VERIFY_ARE_EQUAL(1, containerPeer->m_showContextMenuCount);
        });
    }

    void ItemAutomationPeerIntegrationTests::VerifyItemPeerCultureWithLiveItemsControlPeer()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { itemsControl = nullptr; });
        });

        RunOnUIThread([&]()
        {
            itemsControl = CreateItemsControl();
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The test keeps the ItemsControlAutomationPeer alive for the whole check.
            auto parent = ref new xaml_automation_peers::ItemsControlAutomationPeer(itemsControl);
            auto itemPeer = ref new xaml_automation_peers::ItemAutomationPeer(ref new ItemPeerMocks::ForeignItem(), parent);
            VERIFY_IS_TRUE(AreSameObject(itemPeer->ItemsControlAutomationPeer, parent));

            int culture = -1;
            const HRESULT result = CaptureHResult([&]() { culture = itemPeer->GetCulture(); });
            LOG_OUTPUT(L"GetCulture returned 0x%08x (culture %d).", static_cast<unsigned int>(result), culture);
            // The item has no container, so there is no container culture to report.
            VERIFY_ARE_EQUAL(S_OK, result);
            VERIFY_ARE_EQUAL(0, culture);
            VERIFY_IS_TRUE(AreSameObject(itemPeer->ItemsControlAutomationPeer, parent));
        });
    }

    void ItemAutomationPeerIntegrationTests::VerifyItemPeerCultureAfterItemsControlPeerReleased()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        xaml_automation_peers::ItemAutomationPeer^ itemPeer = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                itemPeer = nullptr;
                itemsControl = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            itemsControl = CreateItemsControl();
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // A separate ItemsControlAutomationPeer that only the item peer refers to (weakly). The last strong
            // reference goes away when this scope ends.
            auto standaloneParent = ref new xaml_automation_peers::ItemsControlAutomationPeer(itemsControl);
            itemPeer = ref new xaml_automation_peers::ItemAutomationPeer(ref new ItemPeerMocks::ForeignItem(), standaloneParent);
            VERIFY_IS_TRUE(AreSameObject(itemPeer->ItemsControlAutomationPeer, standaloneParent));
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->GCCollect();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parent = itemPeer->ItemsControlAutomationPeer;
            VERIFY_IS_NULL(parent);
            if (parent != nullptr)
            {
                return;
            }
            int culture = -1;
            const HRESULT result = CaptureHResult([&]() { culture = itemPeer->GetCulture(); });
            LOG_OUTPUT(L"GetCulture returned 0x%08x (culture %d).", static_cast<unsigned int>(result), culture);
            // Without its ItemsControlAutomationPeer the item peer cannot be resolved.
            VERIFY_ARE_EQUAL(c_elementNotAvailable, result);
            VERIFY_ARE_EQUAL(-1, culture);
        });
    }

} } } } } }
