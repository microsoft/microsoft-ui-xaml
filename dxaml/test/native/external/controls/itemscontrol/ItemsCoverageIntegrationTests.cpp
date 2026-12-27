// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <ItemsCoverageTestHelpers.h>

#undef GetClassName // Conflicts with the automation peer method of the same name.

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    ref class DerivedListViewItemDataPeer sealed : public xaml_automation_peers::ListViewItemDataAutomationPeer
    {
    public:
        DerivedListViewItemDataPeer(Platform::Object^ item, xaml_automation_peers::ListViewBaseAutomationPeer^ parent)
            : xaml_automation_peers::ListViewItemDataAutomationPeer(item, parent) {}
    };

    ref class NamedGroupItemPeer sealed : public xaml_automation_peers::GroupItemAutomationPeer
    {
    public:
        NamedGroupItemPeer(xaml_controls::GroupItem^ owner) : xaml_automation_peers::GroupItemAutomationPeer(owner) {}

    protected:
        Platform::String^ GetClassNameCore() override { return L"NamedGroupItem"; }
    };

    ref class DerivedItemIndexRange sealed : public xaml_data::ItemIndexRange
    {
    public:
        DerivedItemIndexRange(int firstIndex, unsigned int length) : xaml_data::ItemIndexRange(firstIndex, length) {}
    };

    namespace
    {
        // A 300x200 ListView of 40px items.
        xaml_controls::ListView^ LoadList(unsigned int itemCount, const wchar_t* listAttributes = L"")
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
            auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ListView x:Name='list' Width='300' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' ") + listAttributes + L">"
                L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"      <Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"    </Style></ListView.ItemContainerStyle>"
                L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"  </ListView>"
                L"</Grid>").c_str()));
            if (!root)
            {
                return nullptr;
            }
            xaml_controls::ListView^ list = nullptr;
            RunOnUIThread([&]()
            {
                list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                list->ItemsSource = ItemsCoverage::MakeStrings(itemCount);
            });
            TestServices::WindowHelper->WaitForIdle();
            return list;
        }

        // Must run on the UI thread. The ScrollItem provider of a data peer, through QueryInterface and through GetPattern.
        Microsoft::UI::Xaml::Automation::Provider::IScrollItemProvider^ ScrollItemOf(xaml_automation_peers::ListViewItemDataAutomationPeer^ peer)
        {
            auto direct = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IScrollItemProvider^>(peer);
            auto pattern = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IScrollItemProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ScrollItem));
            VERIFY_IS_NOT_NULL(direct);
            VERIFY_IS_NOT_NULL(pattern);
            return direct;
        }

        // Must run on the UI thread. The item's container is realized and lies entirely inside the viewer's viewport.
        void VerifyItemVisibleIn(xaml_controls::ListView^ list, int index, xaml_controls::ScrollViewer^ viewer)
        {
            auto container = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(index));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                const auto top = ItemsCoverage::Origin(container, viewer).Y;
                LOG_OUTPUT(L"Item %d top in viewport: %.2f (viewport %.2f, offset %.2f)", index, top, viewer->ViewportHeight, viewer->VerticalOffset);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(top, -0.5f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(top + 40.0f, static_cast<float>(viewer->ViewportHeight) + 0.5f);
            }
        }

        // Must run on the UI thread. The GroupItem whose content is the group for the source group.
        xaml_controls::GroupItem^ FindGroupItem(xaml_controls::ListView^ list, Platform::Object^ sourceGroup)
        {
            auto candidates = ref new Platform::Collections::Vector<xaml::FrameworkElement^>();
            TreeHelper::GetVisualChildrenByType<xaml::FrameworkElement>(list, candidates);
            for (xaml::FrameworkElement^ element : candidates)
            {
                auto groupItem = dynamic_cast<xaml_controls::GroupItem^>(element);
                if (groupItem && (ItemsCoverage::IsGroupOf(groupItem->Content, sourceGroup) || ItemsCoverage::IsGroupOf(groupItem->DataContext, sourceGroup)))
                {
                    return groupItem;
                }
            }
            return nullptr;
        }

        // Must run on the UI thread.
        bool IsDescendantOf(xaml::DependencyObject^ element, xaml::DependencyObject^ ancestor)
        {
            for (auto current = element; current; current = xaml_media::VisualTreeHelper::GetParent(current))
            {
                if (ControlHelper::AreSameObject(current, ancestor))
                {
                    return true;
                }
            }
            return false;
        }

        // Must run on the UI thread. Verifies [header Button peer, item peers...] and returns the children.
        wfc::IVector<xaml_automation_peers::AutomationPeer^>^ VerifyGroupChildren(xaml_automation_peers::AutomationPeer^ peer, xaml_controls::GroupItem^ groupItem, std::vector<std::wstring> expectedItems)
        {
            auto children = peer->GetChildren();
            VERIFY_IS_NOT_NULL(children);
            if (!children)
            {
                return nullptr;
            }
            LOG_OUTPUT(L"GroupItem peer has %u children.", children->Size);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(expectedItems.size() + 1), children->Size);
            if (children->Size != expectedItems.size() + 1)
            {
                return nullptr;
            }

            auto headerPeer = dynamic_cast<xaml_automation_peers::ButtonAutomationPeer^>(children->GetAt(0));
            VERIFY_IS_NOT_NULL(headerPeer);
            if (headerPeer)
            {
                VERIFY_IS_TRUE(IsDescendantOf(headerPeer->Owner, groupItem));
            }
            for (unsigned int i = 0; i < expectedItems.size(); ++i)
            {
                auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(children->GetAt(i + 1));
                VERIFY_IS_NOT_NULL(itemPeer);
                if (itemPeer)
                {
                    VERIFY_ARE_EQUAL(expectedItems[i], ItemsCoverage::Text(itemPeer->Item));
                }
            }
            return children;
        }
    }

    bool ItemsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsCoverageIntegrationTests::ListViewItemDataPeerScrollIntoViewScrollsList()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadList(50);
        if (!list)
        {
            return;
        }
        xaml_controls::ScrollViewer^ viewer = nullptr;
        xaml_automation_peers::ListViewBaseAutomationPeer^ listPeer = nullptr;
        const int target = 40;

        RunOnUIThread([&]()
        {
            viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            listPeer = dynamic_cast<xaml_automation_peers::ListViewBaseAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            VERIFY_IS_NOT_NULL(viewer);
            VERIFY_IS_NOT_NULL(listPeer);
            if (!viewer || !listPeer)
            {
                return;
            }
            VERIFY_ARE_EQUAL(0.0, viewer->VerticalOffset);
            VERIFY_IS_NULL(list->ContainerFromIndex(target));

            auto dataPeer = ref new xaml_automation_peers::ListViewItemDataAutomationPeer(list->Items->GetAt(target), listPeer);
            VERIFY_ARE_EQUAL(std::wstring(L"i40"), ItemsCoverage::Text(dataPeer->Item));
            auto scrollItem = ScrollItemOf(dataPeer);
            if (scrollItem)
            {
                scrollItem->ScrollIntoView();
            }
        });
        if (!viewer || !listPeer)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(viewer->VerticalOffset, 0.0);
            VerifyItemVisibleIn(list, target, viewer);

            // Back to the first item: the list returns to the top.
            auto firstPeer = ref new xaml_automation_peers::ListViewItemDataAutomationPeer(list->Items->GetAt(0), listPeer);
            auto scrollItem = ScrollItemOf(firstPeer);
            if (scrollItem)
            {
                scrollItem->ScrollIntoView();
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN(viewer->VerticalOffset, 0.5);
            VerifyItemVisibleIn(list, 0, viewer);
        });
    }

    void ItemsCoverageIntegrationTests::ListViewItemDataPeerScrollIntoViewBringsNonScrollingListIntoView()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        auto root = ItemsCoverage::LoadContent(ref new Platform::String(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <ScrollViewer x:Name='outer' Width='350' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <StackPanel>"
            L"      <Border Height='600' Background='Transparent'/>"
            L"      <ListView x:Name='list' Width='300' HorizontalAlignment='Left' ScrollViewer.VerticalScrollMode='Disabled'>"
            L"        <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
            L"          <Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"        </Style></ListView.ItemContainerStyle>"
            L"      </ListView>"
            L"    </StackPanel>"
            L"  </ScrollViewer>"
            L"</Grid>"));
        if (!root)
        {
            return;
        }
        xaml_controls::ListView^ list = nullptr;
        xaml_controls::ScrollViewer^ outer = nullptr;
        RunOnUIThread([&]()
        {
            list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
            outer = safe_cast<xaml_controls::ScrollViewer^>(root->FindName(L"outer"));
            list->ItemsSource = ItemsCoverage::MakeStrings(5);
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::ScrollViewer^ inner = nullptr;
        xaml_automation_peers::ListViewBaseAutomationPeer^ listPeer = nullptr;
        RunOnUIThread([&]()
        {
            inner = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            listPeer = dynamic_cast<xaml_automation_peers::ListViewBaseAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            VERIFY_IS_NOT_NULL(inner);
            VERIFY_IS_NOT_NULL(listPeer);
            VERIFY_ARE_EQUAL(0.0, outer->VerticalOffset);
            if (!listPeer)
            {
                return;
            }
            auto scrollItem = ScrollItemOf(ref new xaml_automation_peers::ListViewItemDataAutomationPeer(list->Items->GetAt(4), listPeer));
            if (scrollItem)
            {
                scrollItem->ScrollIntoView();
            }
        });
        if (!inner || !listPeer)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        double offsetAfterFirstScroll = 0;
        RunOnUIThread([&]()
        {
            offsetAfterFirstScroll = outer->VerticalOffset;
            LOG_OUTPUT(L"Outer offset %.2f, inner offset %.2f", outer->VerticalOffset, inner->VerticalOffset);
            // Item 4 starts 600 + 160 px down in a 300px viewport.
            VERIFY_IS_GREATER_THAN(outer->VerticalOffset, 0.0);
            VERIFY_ARE_EQUAL(0.0, inner->VerticalOffset);
            VerifyItemVisibleIn(list, 4, outer);

            // The item is already visible, so a second request does not move the outer viewer.
            auto scrollItem = ScrollItemOf(ref new xaml_automation_peers::ListViewItemDataAutomationPeer(list->Items->GetAt(4), listPeer));
            if (scrollItem)
            {
                scrollItem->ScrollIntoView();
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN(std::abs(outer->VerticalOffset - offsetAfterFirstScroll), 0.5);
            VERIFY_ARE_EQUAL(0.0, inner->VerticalOffset);
        });
    }

    void ItemsCoverageIntegrationTests::DerivedListViewItemDataPeerScrollsItsItem()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadList(50);
        if (!list)
        {
            return;
        }
        xaml_controls::ScrollViewer^ viewer = nullptr;
        const int target = 30;
        RunOnUIThread([&]()
        {
            viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            auto listPeer = dynamic_cast<xaml_automation_peers::ListViewBaseAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            VERIFY_IS_NOT_NULL(viewer);
            VERIFY_IS_NOT_NULL(listPeer);
            if (!viewer || !listPeer)
            {
                return;
            }
            auto derived = ref new DerivedListViewItemDataPeer(list->Items->GetAt(target), listPeer);
            VERIFY_ARE_EQUAL(std::wstring(L"i30"), ItemsCoverage::Text(derived->Item));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"ListViewItem"), derived->GetClassName());
            auto scrollItem = ScrollItemOf(derived);
            if (scrollItem)
            {
                scrollItem->ScrollIntoView();
            }
        });
        if (!viewer)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(viewer->VerticalOffset, 0.0);
            VerifyItemVisibleIn(list, target, viewer);
        });
    }

    void ItemsCoverageIntegrationTests::GroupItemPeerExposesHeaderControlsAndReusesItemPeers()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 600));
        auto groups = ItemsCoverage::MakeGroups({ { L"a0", L"a1" }, {}, { L"c0", L"c1", L"c2" } });
        auto root = ItemsCoverage::LoadContent(ref new Platform::String(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
            L"  <ListView x:Name='list' Width='300' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top' ItemsSource='{Binding Source={StaticResource cvs}}'>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"    <ListView.GroupStyle><GroupStyle HidesIfEmpty='False'>"
            L"      <GroupStyle.HeaderTemplate><DataTemplate><Button Content='hdr'/></DataTemplate></GroupStyle.HeaderTemplate>"
            L"    </GroupStyle></ListView.GroupStyle>"
            L"  </ListView>"
            L"</Grid>"));
        if (!root)
        {
            return;
        }
        xaml_controls::ListView^ list = nullptr;
        RunOnUIThread([&]()
        {
            safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"))->Source = groups;
            list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The ListView peer exists but has not enumerated its children yet, so the first GroupItem peer query creates
            // the item peers and the ListView peer must keep them for the next query.
            auto listPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list);
            VERIFY_IS_NOT_NULL(listPeer);

            auto groupA = FindGroupItem(list, groups->GetAt(0));
            auto groupB = FindGroupItem(list, groups->GetAt(1));
            VERIFY_IS_NOT_NULL(groupA);
            VERIFY_IS_NOT_NULL(groupB);
            if (!groupA || !groupB)
            {
                return;
            }

            auto peerA = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(groupA);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_automation_peers::GroupItemAutomationPeer^>(peerA));
            if (peerA)
            {
                VERIFY_ARE_EQUAL(Platform::StringReference(L"GroupItem"), peerA->GetClassName());
                VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Group, peerA->GetAutomationControlType());
                ItemsCoverage::VerifyIidsAreQueryable(peerA);
                ItemsCoverage::VerifyRuntimeClassAndFactory(peerA, L"Microsoft.UI.Xaml.Automation.Peers.GroupItemAutomationPeer");
            }
            auto first = VerifyGroupChildren(peerA, groupA, { L"a0", L"a1" });
            auto second = VerifyGroupChildren(peerA, groupA, { L"a0", L"a1" });
            if (first && second)
            {
                // Item peers are cached by the ListView peer: the same objects are returned again.
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(first->GetAt(1), second->GetAt(1)));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(first->GetAt(2), second->GetAt(2)));
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(first->GetAt(1), first->GetAt(2)));

                // Each realized item container's own peer raises its UIA events through the item's data peer.
                for (unsigned int i = 1; i < second->Size; ++i)
                {
                    auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(second->GetAt(i));
                    auto container = itemPeer ? dynamic_cast<xaml::UIElement^>(list->ContainerFromItem(itemPeer->Item)) : nullptr;
                    VERIFY_IS_NOT_NULL(container);
                    auto containerPeer = container ? xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(container) : nullptr;
                    VERIFY_IS_NOT_NULL(containerPeer);
                    if (containerPeer)
                    {
                        VERIFY_IS_TRUE(ControlHelper::AreSameObject(containerPeer->EventsSource, itemPeer));
                    }
                }
            }
            VERIFY_IS_NOT_NULL(listPeer->GetChildren());

            // An empty (visible) group has only its header's peers.
            auto peerB = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(groupB);
            VERIFY_IS_NOT_NULL(peerB);
            if (peerB)
            {
                VerifyGroupChildren(peerB, groupB, {});
            }

            // A derived peer keeps the Group control type and the same children, with its own class name.
            auto named = ref new NamedGroupItemPeer(groupA);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"NamedGroupItem"), named->GetClassName());
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Group, named->GetAutomationControlType());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(named->Owner, groupA));
            VerifyGroupChildren(named, groupA, { L"a0", L"a1" });

            HRESULT nullOwnerResult = S_OK;
            try
            {
                auto rejected = ref new xaml_automation_peers::GroupItemAutomationPeer(nullptr);
                LOG_OUTPUT(L"A GroupItemAutomationPeer was created without an owner.");
            }
            catch (Platform::Exception^ e)
            {
                nullOwnerResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, nullOwnerResult);
        });
    }

    void ItemsCoverageIntegrationTests::DerivedItemIndexRangeSelectsItsRange()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadList(8, L"SelectionMode='Multiple'");
        if (!list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto range = ref new DerivedItemIndexRange(2, 3);
            VERIFY_ARE_EQUAL(2, range->FirstIndex);
            VERIFY_ARE_EQUAL(3u, range->Length);
            VERIFY_ARE_EQUAL(4, range->LastIndex);

            auto single = ref new DerivedItemIndexRange(6, 1);
            VERIFY_ARE_EQUAL(6, single->LastIndex);

            list->SelectRange(range);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            std::vector<std::wstring> selected;
            for (Platform::Object^ item : list->SelectedItems)
            {
                selected.push_back(ItemsCoverage::Text(item));
            }
            std::sort(selected.begin(), selected.end());
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(selected.size()));
            if (selected.size() == 3)
            {
                VERIFY_ARE_EQUAL(std::wstring(L"i2"), selected[0]);
                VERIFY_ARE_EQUAL(std::wstring(L"i3"), selected[1]);
                VERIFY_ARE_EQUAL(std::wstring(L"i4"), selected[2]);
            }
            VERIFY_ARE_EQUAL(1u, list->SelectedRanges->Size);
            if (list->SelectedRanges->Size == 1)
            {
                VERIFY_ARE_EQUAL(2, list->SelectedRanges->GetAt(0)->FirstIndex);
                VERIFY_ARE_EQUAL(3u, list->SelectedRanges->GetAt(0)->Length);
            }

            // A one-item range elsewhere adds exactly that item.
            list->SelectRange(ref new DerivedItemIndexRange(6, 1));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            std::vector<std::wstring> selected;
            for (Platform::Object^ item : list->SelectedItems)
            {
                selected.push_back(ItemsCoverage::Text(item));
            }
            VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(selected.size()));
            VERIFY_IS_TRUE(std::find(selected.begin(), selected.end(), std::wstring(L"i6")) != selected.end());
            VERIFY_IS_TRUE(std::find(selected.begin(), selected.end(), std::wstring(L"i5")) == selected.end());
            unsigned int covered = 0;
            for (xaml_data::ItemIndexRange^ selectedRange : list->SelectedRanges)
            {
                covered += selectedRange->Length;
            }
            VERIFY_ARE_EQUAL(4u, covered);
        });
    }

} } } } } }
