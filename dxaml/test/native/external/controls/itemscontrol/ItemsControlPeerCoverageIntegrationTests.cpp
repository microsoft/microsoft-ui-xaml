// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsControlPeerCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <AutomationClient\AutomationClientManager.h>
#include <UIAutomationHelper.h>
#include <ControlHelper.h>
#include "ItemsControlApiCoverageHelpers.h"

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;
using namespace ItemsControlApiCoverageHelpers;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace ItemsControlPeerCoverage
{
    namespace xap = ::Microsoft::UI::Xaml::Automation::Provider;

    // Exposes the protected PeerFromProvider.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ProviderPeerResolver sealed : public xaml_automation_peers::AutomationPeer
    {
    internal:
        ProviderPeerResolver() {}

        xaml_automation_peers::AutomationPeer^ Resolve(xap::IRawElementProviderSimple^ provider)
        {
            return PeerFromProvider(provider);
        }
    };

    // An item peer whose Name, AutomationId and ControlType are not available for the item "Item 1". The other items
    // report their string as Name and AutomationId; "Item 2" is a ListItem and the others are Text.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PartiallyAvailableItemPeer sealed : public xaml_automation_peers::ItemAutomationPeer
    {
    internal:
        PartiallyAvailableItemPeer(Platform::Object^ item, xaml_automation_peers::ItemsControlAutomationPeer^ parent)
            : xaml_automation_peers::ItemAutomationPeer(item, parent)
        {
        }

    protected:
        Platform::String^ GetNameCore() override
        {
            return ItemTextIfAvailable();
        }

        Platform::String^ GetAutomationIdCore() override
        {
            return ItemTextIfAvailable();
        }

        xaml_automation_peers::AutomationControlType GetAutomationControlTypeCore() override
        {
            return Platform::String::CompareOrdinal(ItemTextIfAvailable(), L"Item 2") == 0 ?
                xaml_automation_peers::AutomationControlType::ListItem : xaml_automation_peers::AutomationControlType::Text;
        }

    private:
        Platform::String^ ItemTextIfAvailable()
        {
            auto text = safe_cast<Platform::String^>(Item);
            if (Platform::String::CompareOrdinal(text, L"Item 1") == 0)
            {
                throw ref new Platform::COMException(UIA_E_ELEMENTNOTAVAILABLE);
            }
            return text;
        }
    };

    // An app ItemsControl peer that creates PartiallyAvailableItemPeer item peers.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PartiallyAvailableItemsPeer sealed : public xaml_automation_peers::ItemsControlAutomationPeer
    {
    internal:
        PartiallyAvailableItemsPeer(xaml_controls::ItemsControl^ owner)
            : xaml_automation_peers::ItemsControlAutomationPeer(owner)
        {
        }

    protected:
        xaml_automation_peers::ItemAutomationPeer^ OnCreateItemAutomationPeer(Platform::Object^ item) override
        {
            return ref new PartiallyAvailableItemPeer(item, this);
        }
    };

    // A ListBox that has no automation peer until m_createPeer is set.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class DeferredPeerListBox sealed : public xaml_controls::ListBox
    {
    internal:
        DeferredPeerListBox() {}

        bool m_createPeer = false;

    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            if (!m_createPeer)
            {
                return nullptr;
            }
            return ref new xaml_automation_peers::ListBoxAutomationPeer(this);
        }
    };
}

namespace
{
    using namespace ItemsControlPeerCoverage;

    Platform::Object^ GroupedItem(Platform::Collections::Vector<Platform::Object^>^ groups, unsigned int group, unsigned int index)
    {
        return safe_cast<wfc::IVector<Platform::Object^>^>(groups->GetAt(group))->GetAt(index);
    }

    // A grouped ListView; legacyPanel selects a StackPanel items panel instead of the default ItemsStackPanel.
    xaml_controls::ListView^ LoadGroupedListView(Platform::Collections::Vector<Platform::Object^>^ groups, bool legacyPanel)
    {
        std::wstring markup =
            L"<ListView " XAML_NAMESPACES L" Width='200' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>";
        if (legacyPanel)
        {
            markup += L"<ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>";
        }
        markup +=
            L"  <ListView.GroupStyle>"
            L"    <GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='header'/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle>"
            L"  </ListView.GroupStyle>"
            L"</ListView>";
        auto listView = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        auto source = ref new xaml_data::CollectionViewSource();
        source->IsSourceGrouped = true;
        source->Source = groups;
        listView->ItemsSource = source->View;
        return listView;
    }

    xaml_controls::ListViewItem^ FindItemContainer(xaml::FrameworkElement^ root, const wchar_t* content)
    {
        auto containers = ref new Platform::Collections::Vector<xaml_controls::ListViewItem^>();
        TreeHelper::GetVisualChildrenByType<xaml_controls::ListViewItem>(root, containers);
        for (auto container : containers)
        {
            auto text = dynamic_cast<Platform::String^>(container->Content);
            if (text != nullptr && Platform::String::CompareOrdinal(text, ref new Platform::String(content)) == 0)
            {
                return container;
            }
        }
        return nullptr;
    }

    // The content of the first item container of each GroupItem in visual order, separated by spaces.
    Platform::String^ FirstItemOfEachGroupItem(xaml::FrameworkElement^ root)
    {
        std::wstring result;
        auto groupItems = ref new Platform::Collections::Vector<xaml_controls::GroupItem^>();
        TreeHelper::GetVisualChildrenByType<xaml_controls::GroupItem>(root, groupItems);
        for (auto groupItem : groupItems)
        {
            auto containers = ref new Platform::Collections::Vector<xaml_controls::ListViewItem^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::ListViewItem>(groupItem, containers);
            auto text = containers->Size > 0 ? dynamic_cast<Platform::String^>(containers->GetAt(0)->Content) : nullptr;
            result += (result.empty() ? L"" : L" ") + std::wstring(text != nullptr ? text->Data() : L"?");
        }
        return ref new Platform::String(result.c_str());
    }

    xaml_controls::GroupItem^ GroupItemOf(xaml::DependencyObject^ element)
    {
        while (element != nullptr && dynamic_cast<xaml_controls::GroupItem^>(element) == nullptr)
        {
            element = xaml_media::VisualTreeHelper::GetParent(element);
        }
        return dynamic_cast<xaml_controls::GroupItem^>(element);
    }

    // The peer of an item container that a UIA client reached reports the list's item (data) peer for its item as its
    // EventsSource, so that clients see the item peer in place of the container peer.
    void VerifyContainerEventsSourceIsItemPeer(xaml::UIElement^ container, xaml::UIElement^ list, const wchar_t* expectedItem)
    {
        VERIFY_IS_NOT_NULL(container);
        VERIFY_IS_NOT_NULL(list);
        if (container == nullptr || list == nullptr)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            auto containerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(container);
            VERIFY_IS_NOT_NULL(containerPeer);
            if (containerPeer == nullptr)
            {
                return;
            }
            auto eventsSource = containerPeer->EventsSource;
            LOG_OUTPUT(L"Container peer EventsSource: %s", eventsSource != nullptr ? eventsSource->GetType()->FullName->Data() : L"(null)");
            auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(eventsSource);
            VERIFY_IS_NOT_NULL(itemPeer);
            if (itemPeer == nullptr)
            {
                return;
            }
            VerifyStringValue(expectedItem, itemPeer->Item);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(list), itemPeer->ItemsControlAutomationPeer));
        });
    }

    // Returns the item of the item peer behind a provider returned by FindItemByProperty.
    Platform::Object^ ItemOfProvider(xap::IRawElementProviderSimple^ provider)
    {
        VERIFY_IS_NOT_NULL(provider);
        if (provider == nullptr)
        {
            return nullptr;
        }
        auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>((ref new ProviderPeerResolver())->Resolve(provider));
        VERIFY_IS_NOT_NULL(itemPeer);
        return itemPeer != nullptr ? itemPeer->Item : nullptr;
    }

    // Asks the in-proc UIA client for the focused element (a bottom-up lookup), verifies its name and control type, and
    // that the list with the given AutomationId is reached within a few parent steps. verifyBeforeAncestorWalk (optional) runs
    // right after the focused element is resolved, before any parent lookup; verifyWhileHeld runs after the walk while the
    // client still holds the focused element (releasing it lets the list release the item peer it created for the lookup).
    void VerifyUiaFocusedListItem(const wchar_t* expectedName, const wchar_t* listAutomationId, const std::function<void()>& verifyWhileHeld,
        const std::function<void()>& verifyBeforeAncestorWalk = nullptr)
    {
        // GetFocusedElement is system-wide, so the test window must hold the foreground focus. IsFocusedWindow alone always
        // reports true when hosted in WPF (XamlIslandRoot), so the foreground window is checked as well.
        if (!TestServices::Utilities->IsOneCore && !TestServices::Utilities->IsXBox)
        {
            if (!TestServices::WindowHelper->IsForegroundWindow || !TestServices::WindowHelper->IsFocusedWindow)
            {
                LOG_OUTPUT(L"Test app does not have window focus; bringing it to the foreground.");
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }
            VERIFY_IS_TRUE(TestServices::WindowHelper->IsForegroundWindow);
            VERIFY_IS_TRUE(TestServices::WindowHelper->IsFocusedWindow);
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto clientManager = std::make_shared<AutomationClient::AutomationClientManager>();
            wrl::ComPtr<IUIAutomation> automation;
            clientManager->GetAutomation(&automation);
            VERIFY_IS_NOT_NULL(automation.Get());
            if (automation == nullptr)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationElement> focused;
            VERIFY_SUCCEEDED(automation->GetFocusedElement(&focused));
            VERIFY_IS_NOT_NULL(focused.Get());
            if (focused == nullptr)
            {
                return;
            }
            AutoBSTR name;
            VERIFY_SUCCEEDED(focused->get_CurrentName(name.ReleaseAndGetAddressOf()));
            // AutoBSTR::VerifyAreEqual calls wcscmp, so a null name must fail here.
            VERIFY_IS_NOT_NULL(name.Get());
            AutoBSTR::VerifyAreEqual(expectedName, name);
            CONTROLTYPEID controlType = 0;
            VERIFY_SUCCEEDED(focused->get_CurrentControlType(&controlType));
            VERIFY_ARE_EQUAL(UIA_ListItemControlTypeId, controlType);
            if (verifyBeforeAncestorWalk)
            {
                verifyBeforeAncestorWalk();
            }

            bool foundList = false;
            wrl::ComPtr<IUIAutomationElement> current = focused;
            for (int depth = 0; depth < 3 && !foundList && current != nullptr; depth++)
            {
                wrl::ComPtr<IUIAutomationElement> parent;
                parent.Attach(clientManager->GetParent(current.Get()));
                if (parent == nullptr)
                {
                    break;
                }
                CONTROLTYPEID parentType = 0;
                AutoBSTR parentId;
                VERIFY_SUCCEEDED(parent->get_CurrentControlType(&parentType));
                VERIFY_SUCCEEDED(parent->get_CurrentAutomationId(parentId.ReleaseAndGetAddressOf()));
                LOG_OUTPUT(L"Ancestor %d: control type %d, AutomationId '%s'.", depth + 1, parentType, static_cast<bool>(parentId) ? static_cast<BSTR>(parentId) : L"");
                foundList = static_cast<bool>(parentId) && wcscmp(listAutomationId, parentId) == 0 && parentType == UIA_ListControlTypeId;
                current = parent;
            }
            VERIFY_IS_TRUE(foundList);
            verifyWhileHeld();
        });
    }
}
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    bool ItemsControlPeerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsControlPeerCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsControlPeerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsControlPeerCoverageIntegrationTests::FindItemByPropertyRescanAndUnavailableItems()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListView^ listView = nullptr;
        const int itemCount = 300;
        const int selectedIndex = 250;

        RunOnUIThread([&]()
        {
            // Every realized container has the AutomationId 'row'.
            listView = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(
                L"<ListView " XAML_NAMESPACES L" Width='200' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ListView.ItemContainerStyle>"
                L"    <Style TargetType='ListViewItem'><Setter Property='AutomationProperties.AutomationId' Value='row'/></Style>"
                L"  </ListView.ItemContainerStyle>"
                L"</ListView>"));
            listView->ItemsSource = MakeStrings(L"Item ", itemCount);
            listView->SelectedIndex = selectedIndex;
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (listView == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto panel = dynamic_cast<xaml_controls::ItemsStackPanel^>(listView->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(panel);
            if (panel == nullptr)
            {
                return;
            }
            const int lastRealized = panel->LastCacheIndex;
            LOG_OUTPUT(L"Precondition: items 0..%d are realized; the selected item and the items after it are not.", lastRealized);
            VERIFY_IS_NOT_NULL(listView->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(listView->ContainerFromIndex(lastRealized));
            VERIFY_IS_LESS_THAN(lastRealized + 1, selectedIndex);
            VERIFY_IS_NULL(listView->ContainerFromIndex(lastRealized + 1));
            VERIFY_IS_NULL(listView->ContainerFromIndex(selectedIndex));
            VERIFY_IS_NULL(listView->ContainerFromIndex(260));

            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(listView);
            VERIFY_IS_NOT_NULL(peer);
            auto provider = peer != nullptr ? dynamic_cast<xap::IItemContainerProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ItemContainer)) : nullptr;
            VERIFY_IS_NOT_NULL(provider);
            if (provider == nullptr)
            {
                return;
            }

            LOG_OUTPUT(L"Searching without a property walks the items in order after the start item.");
            auto first = provider->FindItemByProperty(nullptr, nullptr, nullptr);
            VerifyStringValue(L"Item 0", ItemOfProvider(first));
            auto second = provider->FindItemByProperty(first, nullptr, nullptr);
            VerifyStringValue(L"Item 1", ItemOfProvider(second));
            auto third = provider->FindItemByProperty(second, nullptr, nullptr);
            VerifyStringValue(L"Item 2", ItemOfProvider(third));
            LOG_OUTPUT(L"A start item that is not the previous match still continues right after it.");
            VerifyStringValue(L"Item 2", ItemOfProvider(provider->FindItemByProperty(second, nullptr, nullptr)));
            VerifyStringValue(L"Item 1", ItemOfProvider(provider->FindItemByProperty(first, nullptr, nullptr)));

            LOG_OUTPUT(L"A Name search reaches an unrealized item.");
            VerifyStringValue(L"Item 260", ItemOfProvider(
                provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::NameProperty, ref new Platform::String(L"Item 260"))));

            // Unrealized item peers report ElementNotAvailable for their AutomationId.
            DisableErrorReportingScopeGuard errorReportingGuard;
            auto row = ref new Platform::String(L"row");
            LOG_OUTPUT(L"An AutomationId search matches realized containers in order.");
            auto firstRow = provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::AutomationIdProperty, row);
            VerifyStringValue(L"Item 0", ItemOfProvider(firstRow));
            VerifyStringValue(L"Item 1", ItemOfProvider(provider->FindItemByProperty(firstRow, xaml_automation::AutomationElementIdentifiers::AutomationIdProperty, row)));
            LOG_OUTPUT(L"After the last realized item only unrealized items remain: no match and no failure.");
            auto lastRealizedName = MakeString(L"Item ", lastRealized);
            auto lastRealizedItem = provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::NameProperty, lastRealizedName);
            VerifyStringValue(lastRealizedName->Data(), ItemOfProvider(lastRealizedItem));
            VERIFY_IS_NULL(provider->FindItemByProperty(lastRealizedItem, xaml_automation::AutomationElementIdentifiers::AutomationIdProperty, row));

            LOG_OUTPUT(L"An IsSelected search with the selected item unrealized does not fail and returns no item other than the selected one.");
            // Verified: the search does not fail, and any match is the selected item. Product behaviour:
            // SelectorItemAutomationPeer::get_IsSelectedImpl checks IsEnabled first, which fails with ElementNotAvailable for an
            // item peer without a container, so the unrealized selected item is skipped. Once fixed, require the 'Item 250' peer.
            auto selected = provider->FindItemByProperty(nullptr, xaml_automation::SelectionItemPatternIdentifiers::IsSelectedProperty, true);
            if (selected != nullptr)
            {
                VerifyStringValue(L"Item 250", ItemOfProvider(selected));
            }

            LOG_OUTPUT(L"A property that ItemContainer does not support is rejected with UIA_E_INVALIDOPERATION.");
            VERIFY_THROWS_SPECIFIC_WINRT(
                provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::ClassNameProperty, ref new Platform::String(L"ListViewItem")),
                Platform::COMException^,
                [](Platform::COMException^ e) { return e->HResult == UIA_E_INVALIDOPERATION; });
        });
    }

    void ItemsControlPeerCoverageIntegrationTests::AppDefinedItemsControlPeerOverrides()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;

        RunOnUIThread([&]()
        {
            itemsControl = ref new xaml_controls::ItemsControl();
            itemsControl->ItemsSource = MakeStrings(L"Item ", 3);
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = itemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            if (panel == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(3u, panel->Children->Size);

            // The base OnCreateItemAutomationPeer creates no item peer; the children are not asserted because no public
            // contract defines them for a plain ItemsControl.
            LOG_OUTPUT(L"Getting the children of a base ItemsControlAutomationPeer does not fail.");
            auto children = (ref new xaml_automation_peers::ItemsControlAutomationPeer(itemsControl))->GetChildren();
            LOG_OUTPUT(L"Base peer children: %u", children == nullptr ? 0u : children->Size);

            auto appPeer = ref new PartiallyAvailableItemsPeer(itemsControl);
            auto provider = safe_cast<xap::IItemContainerProvider^>(appPeer);

            LOG_OUTPUT(L"A search without a property returns the app's item peer for the first item.");
            auto first = provider->FindItemByProperty(nullptr, nullptr, nullptr);
            VERIFY_IS_NOT_NULL(first);
            auto firstPeer = dynamic_cast<PartiallyAvailableItemPeer^>((ref new ProviderPeerResolver())->Resolve(first));
            VERIFY_IS_NOT_NULL(firstPeer);
            if (firstPeer != nullptr)
            {
                VerifyStringValue(L"Item 0", firstPeer->Item);
            }

            // The middle item reports ElementNotAvailable; the item before it gives the search a non-matching prior value.
            DisableErrorReportingScopeGuard errorReportingGuard;
            LOG_OUTPUT(L"An item peer that reports ElementNotAvailable never matches, and the search continues after it.");
            VERIFY_IS_NULL(provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::NameProperty, ref new Platform::String(L"Item 1")));
            VERIFY_IS_NULL(provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::AutomationIdProperty, ref new Platform::String(L"Item 1")));
            VerifyStringValue(L"Item 2", ItemOfProvider(
                provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::NameProperty, ref new Platform::String(L"Item 2"))));
            VerifyStringValue(L"Item 2", ItemOfProvider(
                provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::AutomationIdProperty, ref new Platform::String(L"Item 2"))));
            VerifyStringValue(L"Item 2", ItemOfProvider(provider->FindItemByProperty(nullptr, xaml_automation::AutomationElementIdentifiers::ControlTypeProperty,
                static_cast<int>(xaml_automation_peers::AutomationControlType::ListItem))));
        });
    }

    void ItemsControlPeerCoverageIntegrationTests::GroupedListViewCreateItemPeerForUnrealizedItem()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListView^ listView = nullptr;
        auto groups = MakeGroups(30, 10);

        RunOnUIThread([&]()
        {
            listView = LoadGroupedListView(groups, false /*legacyPanel*/);
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (listView == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(listView->ItemsPanelRoot));
            auto listPeer = dynamic_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(listView));
            VERIFY_IS_NOT_NULL(listPeer);
            if (listPeer == nullptr)
            {
                return;
            }

            auto unrealizedItem = GroupedItem(groups, 29, 5);
            LOG_OUTPUT(L"Precondition: the item in the last group is not realized.");
            VERIFY_IS_NULL(listView->ContainerFromItem(unrealizedItem));
            auto unrealizedPeer = listPeer->CreateItemAutomationPeer(unrealizedItem);
            VERIFY_IS_NOT_NULL(unrealizedPeer);
            if (unrealizedPeer != nullptr)
            {
                VerifyStringValue(L"g29-5", unrealizedPeer->Item);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(listPeer, unrealizedPeer->ItemsControlAutomationPeer));
                VERIFY_ARE_EQUAL(ref new Platform::String(L"g29-5"), unrealizedPeer->GetName());
            }

            LOG_OUTPUT(L"CreateItemAutomationPeer rejects a null item.");
            {
                DisableErrorReportingScopeGuard errorReportingGuard;
                VERIFY_THROWS_WINRT(listPeer->CreateItemAutomationPeer(nullptr), Platform::InvalidArgumentException^);
            }

            auto realizedItem = GroupedItem(groups, 0, 1);
            VERIFY_IS_NOT_NULL(listView->ContainerFromItem(realizedItem));
            auto realizedPeer = listPeer->CreateItemAutomationPeer(realizedItem);
            VERIFY_IS_NOT_NULL(realizedPeer);
            if (realizedPeer != nullptr)
            {
                VerifyStringValue(L"g0-1", realizedPeer->Item);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(listPeer, realizedPeer->ItemsControlAutomationPeer));
                LOG_OUTPUT(L"With a modern panel a realized grouped item reports its position and set size within its group.");
                VERIFY_ARE_EQUAL(2, realizedPeer->GetPositionInSet());
                VERIFY_ARE_EQUAL(10, realizedPeer->GetSizeOfSet());
            }
        });
    }

    void ItemsControlPeerCoverageIntegrationTests::LegacyGroupedListViewScrollAndGroupRemoval()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::ListViewItem^ target = nullptr;
        xaml_controls::GroupItem^ groupItem = nullptr;
        auto groups = MakeGroups(10, 5);

        RunOnUIThread([&]()
        {
            listView = LoadGroupedListView(groups, true /*legacyPanel*/);
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (listView == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::StackPanel^>(listView->ItemsPanelRoot));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"g0-0 g1-0 g2-0 g3-0 g4-0 g5-0 g6-0 g7-0 g8-0 g9-0"), FirstItemOfEachGroupItem(listView));
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(listView);
            target = FindItemContainer(listView, L"g8-2");
            VERIFY_IS_NOT_NULL(scrollViewer);
            VERIFY_IS_NOT_NULL(target);
            if (scrollViewer == nullptr || target == nullptr)
            {
                return;
            }
            const double top = target->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"Precondition: the target item is below the viewport (top %f, viewport %f).", top, scrollViewer->ViewportHeight);
            VERIFY_IS_GREATER_THAN(top, scrollViewer->ViewportHeight);

            listView->ScrollIntoView(GroupedItem(groups, 8, 2));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (scrollViewer == nullptr || target == nullptr)
            {
                return;
            }
            const double top = target->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"After ScrollIntoView: top %f, height %f, viewport %f.", top, target->ActualHeight, scrollViewer->ViewportHeight);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(top, -0.5);
            VERIFY_IS_LESS_THAN_OR_EQUAL(top + target->ActualHeight, scrollViewer->ViewportHeight + 0.5);

            auto listPeer = dynamic_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(listView));
            VERIFY_IS_NOT_NULL(listPeer);
            if (listPeer != nullptr)
            {
                auto itemPeer = listPeer->CreateItemAutomationPeer(GroupedItem(groups, 1, 2));
                VERIFY_IS_NOT_NULL(itemPeer);
                if (itemPeer != nullptr)
                {
                    // Item 2 of group 1 (5 items per group): its 1-based position is 3 within its group and 8 in the flat list.
                    // ItemsControlAutomationPeer::GetPositionInSetHelper computes the in-group position only through a modern panel
                    // (see GroupedListViewCreateItemPeerForUnrealizedItem); for legacy grouping it keeps the 'not set' default (-1)
                    // so that the UIA client computes it. Either is a valid grouped answer; the flat-list position never is.
                    const int position = itemPeer->GetPositionInSet();
                    LOG_OUTPUT(L"Legacy grouped item PositionInSet: %d", position);
                    VERIFY_ARE_NOT_EQUAL(8, position);
                    VERIFY_IS_TRUE(position == -1 || position == 3);
                }
            }

            groupItem = GroupItemOf(FindItemContainer(listView, L"g2-0"));
            VERIFY_IS_NOT_NULL(groupItem);
            if (groupItem == nullptr)
            {
                return;
            }
            const double groupTop = groupItem->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"Precondition: the GroupItem of group 2 is above the viewport (top %f).", groupTop);
            VERIFY_IS_LESS_THAN(groupTop, 0.0);
            LOG_OUTPUT(L"ScrollIntoView of a group (its CollectionViewGroup.Group) brings the group's GroupItem into view.");
            auto view = safe_cast<xaml_data::ICollectionView^>(listView->ItemsSource);
            listView->ScrollIntoView(safe_cast<xaml_data::ICollectionViewGroup^>(view->CollectionGroups->GetAt(2))->Group);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (scrollViewer == nullptr || groupItem == nullptr)
            {
                return;
            }
            const double top = groupItem->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"After ScrollIntoView(group 2): GroupItem top %f, height %f, viewport %f.", top, groupItem->ActualHeight, scrollViewer->ViewportHeight);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(top, -0.5);
            VERIFY_IS_LESS_THAN(top, scrollViewer->ViewportHeight);
            if (groupItem->ActualHeight <= scrollViewer->ViewportHeight)
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(top + groupItem->ActualHeight, scrollViewer->ViewportHeight + 0.5);
            }
            groupItem = nullptr;

            groups->RemoveAt(4);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The removed middle group's GroupItem and item containers are gone; the other groups keep their order.");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"g0-0 g1-0 g2-0 g3-0 g5-0 g6-0 g7-0 g8-0 g9-0"), FirstItemOfEachGroupItem(listView));
            for (int index = 0; index < 5; index++)
            {
                VERIFY_IS_NULL(FindItemContainer(listView, MakeString(L"g4-", index)->Data()));
            }
            VERIFY_IS_NOT_NULL(FindItemContainer(listView, L"g3-4"));
            VERIFY_IS_NOT_NULL(FindItemContainer(listView, L"g5-0"));
            VERIFY_IS_NOT_NULL(FindItemContainer(listView, L"g9-4"));
            target = nullptr;
            scrollViewer = nullptr;
        });
    }

    void ItemsControlPeerCoverageIntegrationTests::BottomUpItemPeerResolvesItemsControlEventsSource()
    {
        TestCleanupWrapper cleanup;
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        DeferredPeerListBox^ listBox = nullptr;
        xaml_controls::ListBoxItem^ listBoxItem = nullptr;
        xaml_automation_peers::AutomationPeer^ scrollViewerPeer = nullptr;

        RunOnUIThread([&]()
        {
            listBox = ref new DeferredPeerListBox();
            listBox->Width = 200;
            listBox->Height = 200;
            listBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            listBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            xaml_automation::AutomationProperties::SetAutomationId(listBox, L"DeferredPeerList");
            listBox->ItemsSource = MakeStrings(L"Item ", 5);
            // An app-derived control is hosted in a Grid; the test window host does not accept it as its direct content.
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(listBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (listBox == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            listBoxItem = dynamic_cast<xaml_controls::ListBoxItem^>(listBox->ContainerFromIndex(1));
            auto scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(listBox);
            VERIFY_IS_NOT_NULL(listBoxItem);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (listBoxItem == nullptr || scrollViewer == nullptr)
            {
                return;
            }

            LOG_OUTPUT(L"The template ScrollViewer's peer is created while the ListBox has no peer.");
            scrollViewerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scrollViewer);
            VERIFY_IS_NOT_NULL(scrollViewerPeer);
            VERIFY_IS_NULL(xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(listBox));
            if (scrollViewerPeer != nullptr)
            {
                VERIFY_IS_NULL(scrollViewerPeer->EventsSource);
            }

            listBox->m_createPeer = true;
            VERIFY_IS_TRUE(listBoxItem->Focus(xaml::FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Resolving the focused item bottom-up makes the ListBoxItem peer's EventsSource the ListBox's item peer for 'Item 1' before any parent lookup, and it stays so while the client holds the item.");
        VerifyUiaFocusedListItem(L"Item 1", L"DeferredPeerList", [&]()
        {
            VerifyContainerEventsSourceIsItemPeer(listBoxItem, listBox, L"Item 1");
        },
        [&]()
        {
            VerifyContainerEventsSourceIsItemPeer(listBoxItem, listBox, L"Item 1");
        });

        RunOnUIThread([&]()
        {
            if (listBoxItem == nullptr || scrollViewerPeer == nullptr)
            {
                return;
            }
            LOG_OUTPUT(L"The list's peer, created during the bottom-up lookup, now stands in for the template ScrollViewer.");
            auto listBoxPeer = xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(listBox);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_automation_peers::ListBoxAutomationPeer^>(listBoxPeer));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(listBoxPeer, scrollViewerPeer->EventsSource));
            scrollViewerPeer = nullptr;
            listBoxItem = nullptr;
            listBox = nullptr;
        });

        LOG_OUTPUT(L"Second scene: a ListView grouped with a legacy StackPanel.");
        auto groups = MakeGroups(3, 3);
        xaml_controls::ListView^ legacyListView = nullptr;
        xaml_controls::ListViewItem^ listViewItem = nullptr;
        RunOnUIThread([&]()
        {
            legacyListView = LoadGroupedListView(groups, true /*legacyPanel*/);
            xaml_automation::AutomationProperties::SetAutomationId(legacyListView, L"LegacyGroupedList");
            TestServices::WindowHelper->WindowContent = legacyListView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            listViewItem = FindItemContainer(legacyListView, L"g1-2");
            VERIFY_IS_NOT_NULL(listViewItem);
            if (listViewItem != nullptr)
            {
                VERIFY_IS_TRUE(listViewItem->Focus(xaml::FocusState::Programmatic));
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Inside a legacy GroupItem the ListViewItem peer's EventsSource is also the ListView's item peer for 'g1-2'.");
        VerifyUiaFocusedListItem(L"g1-2", L"LegacyGroupedList", [&]()
        {
            VerifyContainerEventsSourceIsItemPeer(listViewItem, legacyListView, L"g1-2");
        });

        RunOnUIThread([&]()
        {
            listViewItem = nullptr;
            legacyListView = nullptr;
        });
    }

} } } } } }
