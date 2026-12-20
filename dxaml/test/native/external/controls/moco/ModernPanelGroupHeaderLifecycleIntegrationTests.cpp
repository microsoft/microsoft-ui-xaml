// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ModernPanelGroupHeaderLifecycleIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MoCo {

    namespace
    {
        const double NaN = std::numeric_limits<double>::quiet_NaN();
        using Groups = Platform::Collections::Vector<Platform::Object^>;

        struct GroupScene
        {
            xaml_controls::Button^ button = nullptr;
            xaml_controls::ListView^ list = nullptr;
            xaml_controls::ScrollViewer^ sv = nullptr;
            xaml_controls::ItemsStackPanel^ panel = nullptr;
            xaml_data::CollectionViewSource^ cvs = nullptr;
            explicit operator bool() const { return sv != nullptr && panel != nullptr; }
        };

        Groups^ MakeGroup(const std::wstring& name, int count)
        {
            auto group = ref new Groups();
            for (int j = 0; j < count; ++j)
            {
                group->Append(ref new Platform::String((name + L"i" + std::to_wstring(j)).c_str()));
            }
            return group;
        }

        Groups^ MakeGroups(int groupCount, int itemsPerGroup)
        {
            auto groups = ref new Groups();
            for (int g = 0; g < groupCount; ++g)
            {
                groups->Append(MakeGroup(L"g" + std::to_wstring(g), itemsPerGroup));
            }
            return groups;
        }

        // A Button followed by a default-templated grouped ListView (a grouped ItemsStackPanel without the template's
        // ScrollViewer never goes idle). Headers and items are exactly 30px tall.
        GroupScene LoadGroupedList(int height, Groups^ groups, const std::wstring& panelAttributes, const std::wstring& groupStyleAttributes = L"",
            const std::function<void(xaml_controls::ListView^)>& configure = nullptr)
        {
            const std::wstring markup =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<Button Content='b'/><ListView Width='200' Height='" + std::to_wstring(height) + L"'>"
                L"<ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='MinHeight' Value='0'/><Setter Property='Height' Value='30'/></Style></ListView.ItemContainerStyle>"
                L"<ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel " + panelAttributes + L"/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"<ListView.GroupStyle><GroupStyle " + groupStyleAttributes + L"><GroupStyle.HeaderContainerStyle><Style TargetType='ListViewHeaderItem'>"
                L"<Setter Property='MinHeight' Value='0'/><Setter Property='Height' Value='30'/><Setter Property='Margin' Value='0'/><Setter Property='Padding' Value='0'/>"
                L"</Style></GroupStyle.HeaderContainerStyle></GroupStyle></ListView.GroupStyle></ListView></StackPanel>";
            GroupScene scene;
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                scene.button = safe_cast<xaml_controls::Button^>(root->Children->GetAt(0));
                scene.list = safe_cast<xaml_controls::ListView^>(root->Children->GetAt(1));
                if (configure)
                {
                    configure(scene.list);
                }
                scene.cvs = ref new xaml_data::CollectionViewSource();
                scene.cvs->IsSourceGrouped = true;
                scene.cvs->Source = groups;
                scene.list->ItemsSource = scene.cvs->View;
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                scene.sv = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
                scene.panel = dynamic_cast<xaml_controls::ItemsStackPanel^>(scene.list->ItemsPanelRoot);
            });
            VERIFY_IS_NOT_NULL(scene.sv);
            VERIFY_IS_NOT_NULL(scene.panel);
            return scene;
        }

        // Realized header showing the given group, skipping headers parked off screen by the panel. UI thread only.
        xaml_controls::ListViewHeaderItem^ FindHeader(const GroupScene& scene, Platform::Object^ group)
        {
            for (xaml::UIElement^ child : scene.panel->Children)
            {
                auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(child);
                if (header && ControlHelper::AreSameObject(header->Content, group) && PositionIn(header, scene.panel).X > -10000)
                {
                    return header;
                }
            }
            return nullptr;
        }

        double HeaderTop(const GroupScene& scene, Platform::Object^ group)
        {
            double top = NaN;
            RunOnUIThread([&]() { top = TopIn(FindHeader(scene, group), scene.sv); });
            return top;
        }

        int GroupIndexOf(Groups^ groups, Platform::Object^ group)
        {
            for (unsigned int g = 0; g < groups->Size; ++g)
            {
                if (ControlHelper::AreSameObject(groups->GetAt(g), group))
                {
                    return static_cast<int>(g);
                }
            }
            return -1;
        }

        void VerifyInViewport(double top, double viewportHeight, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: top %.2f", what, top);
            VERIFY_IS_TRUE(top >= -0.5 && top + 30 <= viewportHeight + 0.5);
        }

        // The group's header sits at headerPanelY in panel coordinates with its first item directly below it.
        void VerifyGroupLayout(const GroupScene& scene, Groups^ group, double headerPanelY)
        {
            double headerY = NaN, itemY = NaN;
            bool linked = false;
            RunOnUIThread([&]()
            {
                auto header = FindHeader(scene, group);
                auto item = scene.list->ContainerFromItem(group->GetAt(0));
                headerY = TopIn(header, scene.panel);
                itemY = TopIn(item, scene.panel);
                linked = header && item && ControlHelper::AreSameObject(scene.list->GroupHeaderContainerFromItemContainer(item), header);
            });
            VerifyNear(headerPanelY, headerY, L"header y");
            VerifyNear(headerPanelY + 30, itemY, L"first item y");
            VERIFY_IS_TRUE(linked);
        }

        // ItemsControl's internal group header mapping (dxaml\xcp\dxaml\lib\winrtgeneratedclasses\IGroupHeaderMapping.g.h),
        // the only way to call HeaderFromGroup. The out parameters are IDependencyObject** in the product.
        struct __declspec(uuid("785ff7cd-7787-45bd-bc64-5fa4b48d619e")) __declspec(novtable) IGroupHeaderMappingInternal : public IInspectable
        {
            virtual HRESULT STDMETHODCALLTYPE GroupFromHeader(IInspectable* header, IInspectable** group) = 0;
            virtual HRESULT STDMETHODCALLTYPE HeaderFromGroup(IInspectable* group, IInspectable** header) = 0;
            virtual HRESULT STDMETHODCALLTYPE IndexFromHeader(IInspectable* header, BOOLEAN excludeHiddenEmptyGroups, INT* index) = 0;
            virtual HRESULT STDMETHODCALLTYPE HeaderFromIndex(INT index, IInspectable** header) = 0;
            virtual HRESULT STDMETHODCALLTYPE GroupHeaderContainerFromItemContainer(IInspectable* itemContainer, IInspectable** header) = 0;
        };

        wrl::ComPtr<IGroupHeaderMappingInternal> GetGroupHeaderMapping(xaml_controls::ListView^ list)
        {
            wrl::ComPtr<IGroupHeaderMappingInternal> mapping;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(list)->QueryInterface(IID_PPV_ARGS(&mapping)));
            return mapping;
        }

        // UI thread only. Counts the groups for which HeaderFromGroup doesn't return the realized header at the group's
        // index (or null when there is none), and the groups with a realized header.
        int CountHeaderFromGroupMismatches(const GroupScene& scene, int* realized)
        {
            auto mapping = GetGroupHeaderMapping(scene.list);
            auto collectionGroups = scene.cvs->View->CollectionGroups;
            int mismatches = 0;
            *realized = 0;
            for (unsigned int g = 0; mapping && g < collectionGroups->Size; ++g)
            {
                wrl::ComPtr<IInspectable> byIndex;
                wrl::ComPtr<IInspectable> byGroup;
                VERIFY_SUCCEEDED(mapping->HeaderFromIndex(static_cast<INT>(g), &byIndex));
                VERIFY_SUCCEEDED(mapping->HeaderFromGroup(reinterpret_cast<IInspectable*>(collectionGroups->GetAt(g)), &byGroup));
                *realized += byIndex ? 1 : 0;
                if (!ControlHelper::AreSameObject(byIndex.Get(), byGroup.Get()))
                {
                    LOG_OUTPUT(L"HeaderFromGroup mismatch for group %u", g);
                    ++mismatches;
                }
            }
            return mismatches;
        }
    }

    bool ModernPanelGroupHeaderLifecycleIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ModernPanelGroupHeaderLifecycleIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ModernPanelGroupHeaderLifecycleIntegrationTests::ScrollIntoViewEarlierGroupFromEndAlignsHeaderAtTop()
    {
        TestCleanupWrapper cleanup;
        auto groups = MakeGroups(10, 20); // 630px per group
        auto scene = LoadGroupedList(300, groups, L"AreStickyGroupHeadersEnabled='False'");
        if (!scene)
        {
            return;
        }
        ChangeViewAndWait(scene.sv, nullptr, ReadView(scene.sv).scrollableHeight, nullptr, true /*disableAnimation*/);
        VERIFY_IS_TRUE(std::isnan(HeaderTop(scene, groups->GetAt(3))));

        RunOnUIThread([&]() { scene.list->ScrollIntoView(groups->GetAt(3), xaml_controls::ScrollIntoViewAlignment::Leading); });
        TestServices::WindowHelper->WaitForIdle();

        double headerTop = NaN, itemTop = NaN;
        bool itemUnderHeader = false;
        RunOnUIThread([&]()
        {
            auto header = FindHeader(scene, groups->GetAt(3));
            auto item = scene.list->ContainerFromIndex(60);
            headerTop = TopIn(header, scene.sv);
            itemTop = TopIn(item, scene.sv);
            itemUnderHeader = header && item && ControlHelper::AreSameObject(scene.list->GroupHeaderContainerFromItemContainer(item), header);
        });
        VerifyNear(0, headerTop, L"group 3 header top");
        VerifyNear(30, itemTop, L"item g3i0 top");
        VERIFY_IS_TRUE(itemUnderHeader);
        VerifyNear(3 * 630, ReadView(scene.sv).verticalOffset, L"offset");
    }

    void ModernPanelGroupHeaderLifecycleIntegrationTests::PendingGroupScrollIntoViewSurvivesGroupInsertAndRemove()
    {
        TestCleanupWrapper cleanup;
        auto groups = MakeGroups(20, 3); // 120px per group
        auto scene = LoadGroupedList(300, groups, L"AreStickyGroupHeadersEnabled='False'");
        if (!scene)
        {
            return;
        }
        auto target = safe_cast<Groups^>(groups->GetAt(6));

        // Groups inserted or removed before a pending group ScrollIntoView runs: the list stays laid out contiguously
        // around the target. ModernCollectionBasePanel::ScrollGroupHeaderIntoView's deferred command keeps the group index
        // captured at call time (only the stored focused header's index is shifted), so it scrolls to the wrong group
        // (after RemoveAt(0) the target ends above the viewport). Once fixed, also assert that the target header is at
        // the viewport top.
        RunOnUIThread([&]()
        {
            scene.list->ScrollIntoView(target, xaml_controls::ScrollIntoViewAlignment::Leading);
            groups->InsertAt(0, MakeGroup(L"n", 3));
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"offset after insert %.1f", ReadView(scene.sv).verticalOffset);
        VerifyGroupLayout(scene, target, 7 * 120);

        ChangeViewAndWait(scene.sv, nullptr, 0.0, nullptr, true /*disableAnimation*/);
        RunOnUIThread([&]()
        {
            scene.list->ScrollIntoView(target, xaml_controls::ScrollIntoViewAlignment::Leading);
            groups->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"offset after remove %.1f", ReadView(scene.sv).verticalOffset);
        VerifyGroupLayout(scene, target, 6 * 120);

        // ScrollIntoView of a group inserted in the same tick (its header is not generated yet).
        ChangeViewAndWait(scene.sv, nullptr, 0.0, nullptr, true /*disableAnimation*/);
        auto inserted = MakeGroup(L"new", 5);
        RunOnUIThread([&]()
        {
            groups->InsertAt(3, inserted);
            scene.list->ScrollIntoView(inserted, xaml_controls::ScrollIntoViewAlignment::Leading);
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNear(0, HeaderTop(scene, inserted), L"inserted group header top");
        VerifyNear(360, ReadView(scene.sv).verticalOffset, L"offset at inserted group");

        // ScrollIntoView of an item of a group inserted in the same tick: Default alignment puts it at the viewport bottom.
        auto another = MakeGroup(L"another", 5);
        double itemTop = NaN, headerTop = NaN;
        bool headerShowsGroup = false;
        RunOnUIThread([&]()
        {
            groups->InsertAt(5, another);
            scene.list->ScrollIntoView(another->GetAt(2));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto item = scene.list->ContainerFromItem(another->GetAt(2));
            auto header = item ? dynamic_cast<xaml_controls::ContentControl^>(scene.list->GroupHeaderContainerFromItemContainer(item)) : nullptr;
            itemTop = TopIn(item, scene.sv);
            headerTop = TopIn(header, scene.sv);
            headerShowsGroup = header && ControlHelper::AreSameObject(header->Content, another);
        });
        VERIFY_IS_TRUE(headerShowsGroup);
        VerifyNear(270, itemTop, L"target item top");
        VerifyNear(itemTop - 90, headerTop, L"its header top");
        VerifyNear(480, ReadView(scene.sv).verticalOffset, L"offset at item");
    }

    void ModernPanelGroupHeaderLifecycleIntegrationTests::TabIntoListAfterGroupScrollIntoViewFocusesElementInView()
    {
        TestCleanupWrapper cleanup;
        auto groups = MakeGroups(20, 3);
        auto scene = LoadGroupedList(300, groups, L"AreStickyGroupHeadersEnabled='False'");
        if (!scene)
        {
            return;
        }
        RunOnUIThread([&]() { scene.list->ScrollIntoView(groups->GetAt(6), xaml_controls::ScrollIntoViewAlignment::Leading); });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNear(0, HeaderTop(scene, groups->GetAt(6)), L"group 6 header top");

        // The completed group ScrollIntoView leaves no pending candidate: Tab enters the list on one of its items or
        // headers, brought into view.
        EnsureForegroundWindow();
        FocusTestHelper::EnsureFocus(scene.button, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();
        bool inList = false;
        double top = NaN;
        RunOnUIThread([&]()
        {
            auto focused = dynamic_cast<xaml::UIElement^>(xaml_input::FocusManager::GetFocusedElement(scene.list->XamlRoot));
            inList = focused && TreeHelper::IsAncestorOf(scene.panel, focused) &&
                (dynamic_cast<xaml_controls::ListViewItem^>(focused) || dynamic_cast<xaml_controls::ListViewHeaderItem^>(focused));
            top = TopIn(focused, scene.sv);
        });
        VERIFY_IS_TRUE(inList);
        VerifyInViewport(top, 300, L"focused element after Tab");
    }
    void ModernPanelGroupHeaderLifecycleIntegrationTests::ChoosingGroupHeaderContainerReusesAppAssignedHeaderPerGroup()
    {
        TestCleanupWrapper cleanup;
        struct HeaderLog
        {
            std::map<int, xaml_controls::ListViewHeaderItem^> assigned;
            int calls = 0;
            int rejectedSuggestions = 0;
            int wrongGroup = 0;
        };
        auto log = std::make_shared<HeaderLog>();
        auto groups = MakeGroups(30, 3);
        auto choosing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ChoosingGroupHeaderContainer);

        // Per-group affinity: group g always gets the header the app created for it (never null, never another group's).
        auto scene = LoadGroupedList(300, groups, L"AreStickyGroupHeadersEnabled='False'", L"", [&](xaml_controls::ListView^ list)
        {
            choosing.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ChoosingGroupHeaderContainerEventArgs^>(
                [log, groups](xaml_controls::ListViewBase^, xaml_controls::ChoosingGroupHeaderContainerEventArgs^ args)
            {
                ++log->calls;
                const int g = args->GroupIndex;
                const bool inRange = g >= 0 && static_cast<unsigned int>(g) < groups->Size;
                log->wrongGroup += (inRange && ControlHelper::AreSameObject(groups->GetAt(g), args->Group)) ? 0 : 1;
                auto& header = log->assigned[g];
                if (!header)
                {
                    header = ref new xaml_controls::ListViewHeaderItem();
                }
                if (args->GroupHeaderContainer && !ControlHelper::AreSameObject(args->GroupHeaderContainer, header))
                {
                    ++log->rejectedSuggestions;
                }
                args->GroupHeaderContainer = header;
            }));
        });
        if (!scene)
        {
            return;
        }

        auto verifyHeaders = [&](const wchar_t* step)
        {
            int visible = 0, notAssigned = 0, notLinked = 0;
            RunOnUIThread([&]()
            {
                for (xaml::UIElement^ child : scene.panel->Children)
                {
                    auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(child);
                    double top = TopIn(header, scene.sv);
                    if (!header || !(top > -30 && top < 300))
                    {
                        continue;
                    }
                    ++visible;
                    int g = GroupIndexOf(groups, header->Content);
                    auto it = log->assigned.find(g);
                    notAssigned += (g < 0 || it == log->assigned.end() || !ControlHelper::AreSameObject(it->second, header)) ? 1 : 0;
                    auto item = g >= 0 ? scene.list->ContainerFromIndex(3 * g) : nullptr;
                    notLinked += (item && !ControlHelper::AreSameObject(scene.list->GroupHeaderContainerFromItemContainer(item), header)) ? 1 : 0;
                }
            });
            LOG_OUTPUT(L"%s: visible %d calls %d rejected %d", step, visible, log->calls, log->rejectedSuggestions);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(visible, 2);
            VERIFY_ARE_EQUAL(0, notAssigned);
            VERIFY_ARE_EQUAL(0, notLinked);
            VERIFY_ARE_EQUAL(0, log->wrongGroup);
        };

        verifyHeaders(L"initial");
        ChangeViewAndWait(scene.sv, nullptr, ReadView(scene.sv).scrollableHeight, nullptr, true /*disableAnimation*/);
        verifyHeaders(L"end");
        ChangeViewAndWait(scene.sv, nullptr, 1500.0, nullptr, true /*disableAnimation*/);
        verifyHeaders(L"middle");
        ChangeViewAndWait(scene.sv, nullptr, 0.0, nullptr, true /*disableAnimation*/);
        verifyHeaders(L"start");
        // Scrolling recycled headers, so XAML suggested headers that the app turned down.
        VERIFY_IS_GREATER_THAN(log->rejectedSuggestions, 0);
        RunOnUIThread([&]() { log->assigned.clear(); });
    }

    void ModernPanelGroupHeaderLifecycleIntegrationTests::EmptyGroupsWithLargeGroupPaddingFollowRequestedOffset()
    {
        TestCleanupWrapper cleanup;
        auto groups = MakeGroups(20, 0); // headers only, 430px apart
        auto scene = LoadGroupedList(100, groups, L"AreStickyGroupHeadersEnabled='False' GroupPadding='0,0,0,400'", L"HidesIfEmpty='False'");
        if (!scene)
        {
            return;
        }

        // An offset inside the padding after header 3: no element is in view.
        ChangeViewAndWait(scene.sv, nullptr, 1490.0, nullptr, true /*disableAnimation*/);
        int realized = 0, misplaced = 0;
        RunOnUIThread([&]()
        {
            for (xaml::UIElement^ child : scene.panel->Children)
            {
                auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(child);
                auto origin = header ? PositionIn(header, scene.panel) : wf::Point(-20000, 0);
                if (origin.X > -10000)
                {
                    ++realized;
                    misplaced += origin.Y != 430.0f * GroupIndexOf(groups, header->Content) ? 1 : 0;
                }
            }
        });
        LOG_OUTPUT(L"realized headers %d", realized);
        VerifyNear(1490, ReadView(scene.sv).verticalOffset, L"offset in gap");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(realized, 1);
        VERIFY_ARE_EQUAL(0, misplaced);

        // Header 4 at 20px from the top stays there across a full grouped reset.
        ChangeViewAndWait(scene.sv, nullptr, 1700.0, nullptr, true /*disableAnimation*/);
        VerifyNear(20, HeaderTop(scene, groups->GetAt(4)), L"header 4 top before reset");
        RunOnUIThread([&]() { groups->ReplaceAll(Snapshot(groups)); });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNear(20, HeaderTop(scene, groups->GetAt(4)), L"header 4 top after reset");
        VerifyNear(1700, ReadView(scene.sv).verticalOffset, L"offset after reset");
    }

    void ModernPanelGroupHeaderLifecycleIntegrationTests::RemovingEdgeItemsOfGroupsAtWindowEdgesKeepsLayoutContiguous()
    {
        TestCleanupWrapper cleanup;
        auto groups = MakeGroups(10, 5); // 180px per group; sticky headers on, no cache
        auto scene = LoadGroupedList(300, groups, L"CacheLength='0'");
        if (!scene)
        {
            return;
        }

        // Viewport [155, 455]: g0i4 (last item of group 0, under group 0's sticky header) is the first realized container.
        ChangeViewAndWait(scene.sv, nullptr, 155.0, nullptr, true /*disableAnimation*/);
        auto group0 = safe_cast<Groups^>(groups->GetAt(0));
        Platform::Object^ removed = group0->GetAt(4);
        bool edge = false;
        RunOnUIThread([&]() { edge = scene.list->ContainerFromIndex(4) != nullptr && scene.list->ContainerFromIndex(3) == nullptr; });
        VERIFY_IS_TRUE(edge);
        RunOnUIThread([&]() { group0->RemoveAt(4); });
        TestServices::WindowHelper->WaitForIdle();
        bool removedHasContainer = true;
        RunOnUIThread([&]() { removedHasContainer = scene.list->ContainerFromItem(removed) != nullptr; });
        VERIFY_IS_FALSE(removedHasContainer);
        VerifyGroupLayout(scene, safe_cast<Groups^>(groups->GetAt(1)), 150);
        VerifyGroupLayout(scene, safe_cast<Groups^>(groups->GetAt(2)), 330);

        // Viewport [40, 340]: group 2's header and first item end the realized range.
        ChangeViewAndWait(scene.sv, nullptr, 40.0, nullptr, true /*disableAnimation*/);
        RunOnUIThread([&]() { edge = scene.list->ContainerFromIndex(9) != nullptr && scene.list->ContainerFromIndex(10) == nullptr; });
        VERIFY_IS_TRUE(edge);
        auto group2 = safe_cast<Groups^>(groups->GetAt(2));
        removed = group2->GetAt(0);
        RunOnUIThread([&]() { group2->RemoveAt(0); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { removedHasContainer = scene.list->ContainerFromItem(removed) != nullptr; });
        VERIFY_IS_FALSE(removedHasContainer);
        VerifyNear(290, HeaderTop(scene, group2), L"group 2 header top");
        ChangeViewAndWait(scene.sv, nullptr, 150.0, nullptr, true /*disableAnimation*/);
        VerifyGroupLayout(scene, safe_cast<Groups^>(groups->GetAt(1)), 150);
        VerifyGroupLayout(scene, group2, 330);
    }

    void ModernPanelGroupHeaderLifecycleIntegrationTests::HeaderFromGroupReturnsRealizedHeaderOfGroup()
    {
        TestCleanupWrapper cleanup;
        struct HeaderReuse
        {
            int groupIndex = -1;
            xaml_controls::ListViewHeaderItem^ header = nullptr;
            int handedOut = 0;
        };
        auto reuse = std::make_shared<HeaderReuse>();
        auto groups = MakeGroups(30, 3);
        auto choosing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ChoosingGroupHeaderContainer);

        // When armed, hands the given header out for the given group index (and keeps it from other groups).
        auto scene = LoadGroupedList(300, groups, L"AreStickyGroupHeadersEnabled='False'", L"", [&](xaml_controls::ListView^ list)
        {
            // Without transitions a removed header is recycled right away.
            list->ItemContainerTransitions = ref new xaml_animation::TransitionCollection();
            choosing.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ChoosingGroupHeaderContainerEventArgs^>(
                [reuse](xaml_controls::ListViewBase^, xaml_controls::ChoosingGroupHeaderContainerEventArgs^ args)
            {
                if (!reuse->header)
                {
                    return;
                }
                if (args->GroupIndex == reuse->groupIndex)
                {
                    args->GroupHeaderContainer = reuse->header;
                    reuse->header = nullptr;
                    ++reuse->handedOut;
                }
                else if (ControlHelper::AreSameObject(args->GroupHeaderContainer, reuse->header))
                {
                    args->GroupHeaderContainer = ref new xaml_controls::ListViewHeaderItem();
                }
            }));
        });
        if (!scene)
        {
            return;
        }

        // Runs 'change' on the UI thread, then verifies the lookups right away and again after layout.
        auto verifyAfter = [&](const wchar_t* step, const std::function<void()>& change)
        {
            int realized = 0, mismatches = -1;
            RunOnUIThread([&]()
            {
                change();
                mismatches = CountHeaderFromGroupMismatches(scene, &realized);
            });
            LOG_OUTPUT(L"%s, before layout: %d realized, %d mismatches", step, realized, mismatches);
            VERIFY_ARE_EQUAL(0, mismatches);
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { mismatches = CountHeaderFromGroupMismatches(scene, &realized); });
            LOG_OUTPUT(L"%s, after layout: %d realized, %d mismatches", step, realized, mismatches);
            VERIFY_IS_GREATER_THAN(realized, 0);
            VERIFY_ARE_EQUAL(0, mismatches);
        };

        verifyAfter(L"loaded", []() {});

        // The same header shown again at the same realized position for another group: only the header's group changes.
        // Nothing looks a header up between the change and the check, so the lookup itself has to notice the new group.
        const int groupIndex = 1;
        xaml_controls::ListViewHeaderItem^ header = nullptr;
        Platform::Object^ oldGroup = nullptr;
        RunOnUIThread([&]()
        {
            auto mapping = GetGroupHeaderMapping(scene.list);
            auto collectionGroups = scene.cvs->View->CollectionGroups;
            wrl::ComPtr<IInspectable> byIndex;
            wrl::ComPtr<IInspectable> unrealized;
            VERIFY_SUCCEEDED(mapping->HeaderFromIndex(groupIndex, &byIndex));
            header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(reinterpret_cast<Platform::Object^>(byIndex.Get()));
            oldGroup = collectionGroups->GetAt(groupIndex);
            // Records the groups of all realized headers.
            VERIFY_SUCCEEDED(mapping->HeaderFromGroup(reinterpret_cast<IInspectable*>(collectionGroups->GetAt(collectionGroups->Size - 1)), &unrealized));
            VERIFY_IS_NULL(unrealized.Get());
            reuse->groupIndex = groupIndex;
            reuse->header = header;
            groups->RemoveAt(groupIndex);
            groups->InsertAt(groupIndex, MakeGroup(L"new", 3));
        });
        VERIFY_IS_NOT_NULL(header);
        TestServices::WindowHelper->WaitForIdle();
        bool newGroupFound = false, oldGroupFound = true, sameSlot = false;
        int handedOut = 0, realized = 0, mismatches = -1;
        RunOnUIThread([&]()
        {
            auto mapping = GetGroupHeaderMapping(scene.list);
            wrl::ComPtr<IInspectable> byNewGroup;
            wrl::ComPtr<IInspectable> byOldGroup;
            wrl::ComPtr<IInspectable> byIndex;
            // Look up the new group first: any other lookup could rebuild the cache.
            VERIFY_SUCCEEDED(mapping->HeaderFromGroup(reinterpret_cast<IInspectable*>(scene.cvs->View->CollectionGroups->GetAt(groupIndex)), &byNewGroup));
            VERIFY_SUCCEEDED(mapping->HeaderFromGroup(reinterpret_cast<IInspectable*>(oldGroup), &byOldGroup));
            VERIFY_SUCCEEDED(mapping->HeaderFromIndex(groupIndex, &byIndex));
            newGroupFound = ControlHelper::AreSameObject(reinterpret_cast<IUnknown*>(header), byNewGroup.Get());
            oldGroupFound = byOldGroup != nullptr;
            sameSlot = ControlHelper::AreSameObject(reinterpret_cast<IUnknown*>(header), byIndex.Get());
            handedOut = reuse->handedOut;
            mismatches = CountHeaderFromGroupMismatches(scene, &realized);
        });
        LOG_OUTPUT(L"header reused for another group: handed out %d, same slot %d, new group found %d, old group found %d, %d mismatches",
            handedOut, sameSlot, newGroupFound, oldGroupFound, mismatches);
        VERIFY_ARE_EQUAL(1, handedOut);
        VERIFY_IS_TRUE(sameSlot);
        VERIFY_IS_TRUE(newGroupFound);
        VERIFY_IS_FALSE(oldGroupFound);
        VERIFY_ARE_EQUAL(0, mismatches);

        verifyAfter(L"group replaced", [&]() { groups->SetAt(3, MakeGroup(L"replaced", 3)); });
        verifyAfter(L"group removed", [&]() { groups->RemoveAt(0); });
        verifyAfter(L"group inserted", [&]() { groups->InsertAt(2, MakeGroup(L"inserted", 3)); });

        // Recycling: scroll to the end and back.
        ChangeViewAndWait(scene.sv, nullptr, ReadView(scene.sv).scrollableHeight, nullptr, true /*disableAnimation*/);
        verifyAfter(L"scrolled to the end", []() {});
        ChangeViewAndWait(scene.sv, nullptr, 0.0, nullptr, true /*disableAnimation*/);
        verifyAfter(L"scrolled back", []() {});
    }

} } } } } }
