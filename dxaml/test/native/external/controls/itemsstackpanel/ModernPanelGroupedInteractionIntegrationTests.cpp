// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ModernPanelGroupedInteractionIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <ItemsCoverageTestHelpers.h>
#include <algorithm>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    namespace
    {
        // Note: grouped GetInsertionIndexes may only be probed inside an empty group. For a non-empty group the
        // panel reaches IsLayoutBoundary, which asserts that it is not grouping (chk builds terminate there).

        struct Scene
        {
            xaml::FrameworkElement^ root = nullptr;
            xaml_controls::ListView^ list = nullptr;
            xaml_controls::Panel^ panel = nullptr;
            xaml_controls::ScrollViewer^ viewer = nullptr;
        };

        Scene Finish(xaml::FrameworkElement^ root)
        {
            Scene scene;
            scene.root = root;
            if (!root)
            {
                return scene;
            }
            RunOnUIThread([&]()
            {
                scene.list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                scene.panel = scene.list->ItemsPanelRoot;
                scene.viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
                VERIFY_IS_NOT_NULL(scene.panel);
                VERIFY_IS_NOT_NULL(scene.viewer);
            });
            if (!scene.panel || !scene.viewer)
            {
                scene.list = nullptr;
            }
            return scene;
        }

        // A grouped ListView over a CollectionViewSource (set before the list enters the tree) with fixed-size
        // headers and item containers.
        Scene LoadGrouped(Platform::Collections::Vector<Platform::Object^>^ groups, const std::wstring& listAttributes, const std::wstring& panel,
            const std::wstring& itemSize, const std::wstring& headerSize, bool hidesIfEmpty)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));
            auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
                L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
                L"  <ListView x:Name='list' HorizontalAlignment='Left' VerticalAlignment='Top' SelectionMode='None' ItemsSource='{Binding Source={StaticResource cvs}}' ") + listAttributes + L">"
                L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>" + itemSize +
                L"      <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"    </Style></ListView.ItemContainerStyle>"
                L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"    <ListView.GroupStyle><GroupStyle HidesIfEmpty='" + (hidesIfEmpty ? L"True" : L"False") + L"'>"
                L"      <GroupStyle.HeaderContainerStyle><Style TargetType='ListViewHeaderItem'>" + headerSize +
                L"        <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"      </Style></GroupStyle.HeaderContainerStyle>"
                L"      <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='hdr'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"    </GroupStyle></ListView.GroupStyle>"
                L"    <ListView.ItemsPanel><ItemsPanelTemplate>" + panel + L"</ItemsPanelTemplate></ListView.ItemsPanel>"
                L"  </ListView>"
                L"</Grid>").c_str()),
                [groups](xaml::FrameworkElement^ root)
                {
                    safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"))->Source = groups;
                });
            return Finish(root);
        }

        // An ungrouped ListView of strings with fixed-height item containers.
        Scene LoadFlat(unsigned int itemCount, const std::wstring& listAttributes, const std::wstring& panel, const std::wstring& itemHeight, const std::wstring& extra = L"")
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));
            auto items = ItemsCoverage::MakeStrings(itemCount);
            auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
                L"  <ListView x:Name='list' Width='300' HorizontalAlignment='Left' VerticalAlignment='Top' ") + listAttributes + L">"
                L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"      <Setter Property='Height' Value='" + itemHeight + L"'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"    </Style></ListView.ItemContainerStyle>"
                L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"    <ListView.ItemsPanel><ItemsPanelTemplate>" + panel + L"</ItemsPanelTemplate></ListView.ItemsPanel>"
                + extra +
                L"  </ListView>"
                L"</Grid>").c_str()),
                [items](xaml::FrameworkElement^ root)
                {
                    safe_cast<xaml_controls::ListView^>(root->FindName(L"list"))->ItemsSource = items;
                });
            return Finish(root);
        }

        // Must run on the UI thread. The header container showing the given source group, or null.
        xaml_controls::ListViewHeaderItem^ FindHeader(xaml_controls::ListView^ list, Platform::Object^ sourceGroup)
        {
            auto candidates = ref new Platform::Collections::Vector<xaml::FrameworkElement^>();
            TreeHelper::GetVisualChildrenByType<xaml::FrameworkElement>(list, candidates);
            for (xaml::FrameworkElement^ element : candidates)
            {
                auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(element);
                if (header && (ControlHelper::AreSameObject(header->Content, sourceGroup) || ItemsCoverage::IsGroupOf(header->Content, sourceGroup) ||
                    ItemsCoverage::IsGroupOf(header->DataContext, sourceGroup) || ControlHelper::AreSameObject(header->DataContext, sourceGroup)))
                {
                    return header;
                }
            }
            return nullptr;
        }

        // Must run on the UI thread. Number of items in the group shown by a header (-1 when unknown).
        int GroupSizeOf(xaml_controls::ListViewHeaderItem^ header)
        {
            for (Platform::Object^ candidate : { header->Content, header->DataContext })
            {
                if (auto group = dynamic_cast<xaml_data::ICollectionViewGroup^>(candidate))
                {
                    return static_cast<int>(group->GroupItems->Size);
                }
                if (auto vector = dynamic_cast<wfc::IVector<Platform::Object^>^>(candidate))
                {
                    return static_cast<int>(vector->Size);
                }
            }
            return -1;
        }

        // Must run on the UI thread.
        HRESULT InsertionResult(xaml_controls::Panel^ panel, wf::Point point, int* first, int* second)
        {
            *first = -2;
            *second = -2;
            try
            {
                safe_cast<xaml_controls::IInsertionPanel^>(panel)->GetInsertionIndexes(point, first, second);
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }

        // Must run on the UI thread.
        void VerifyInsertion(xaml_controls::Panel^ panel, wf::Point point, int expectedFirst, int expectedSecond)
        {
            int first = 0;
            int second = 0;
            VERIFY_SUCCEEDED(InsertionResult(panel, point, &first, &second));
            LOG_OUTPUT(L"Insertion at (%.1f, %.1f): first=%d second=%d (expected %d, %d)", point.X, point.Y, first, second, expectedFirst, expectedSecond);
            VERIFY_ARE_EQUAL(expectedFirst, first);
            VERIFY_ARE_EQUAL(expectedSecond, second);
        }

        // Must run on the UI thread. Checks only the index before the insertion point; the index after it is logged.
        // Used at the end of the list, where the reported second index is off by one: ModernCollectionBasePanel::
        // GetInsertionIndexesImpl passes the insertion index to IsLayoutBoundary, an item-index boundary check
        // (StackingLayoutStrategyImpl::IsIndexLayoutBoundary treats the last item index as the end boundary), so the
        // end is detected one insertion index early. The current value is deliberately not pinned.
        void VerifyInsertionFirst(xaml_controls::Panel^ panel, wf::Point point, int expectedFirst)
        {
            int first = 0;
            int second = 0;
            VERIFY_SUCCEEDED(InsertionResult(panel, point, &first, &second));
            LOG_OUTPUT(L"Insertion at (%.1f, %.1f): first=%d second=%d (expected first %d)", point.X, point.Y, first, second, expectedFirst);
            VERIFY_ARE_EQUAL(expectedFirst, first);
        }

        // Must run on the UI thread.
        void VerifyInsertionNotImplemented(xaml_controls::Panel^ panel, wf::Point point)
        {
            int first = 0;
            int second = 0;
            const HRESULT result = InsertionResult(panel, point, &first, &second);
            LOG_OUTPUT(L"Insertion at (%.1f, %.1f): 0x%08x", point.X, point.Y, result);
            // The grouped route is not supported; only the failure (not its exact code) is the contract.
            VERIFY_IS_TRUE(FAILED(result));
        }

        int FocusedIndex(xaml_controls::ListView^ list)
        {
            int index = -1;
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
                index = focused ? list->IndexFromContainer(focused) : -1;
            });
            LOG_OUTPUT(L"Focused item: %d", index);
            return index;
        }

        void PressAndCheck(xaml_controls::ListView^ list, bool pageDown, int expectedIndex)
        {
            if (pageDown)
            {
                TestServices::KeyboardHelper->PageDown();
            }
            else
            {
                TestServices::KeyboardHelper->PageUp();
            }
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(expectedIndex, FocusedIndex(list));
        }

        void FocusItem(xaml_controls::ListView^ list, int index)
        {
            xaml_controls::Control^ container = nullptr;
            RunOnUIThread([&]()
            {
                list->ScrollIntoView(list->Items->GetAt(index));
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(index)); });
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                FocusTestHelper::EnsureFocus(container, xaml::FocusState::Keyboard, 3);
            }
            TestServices::WindowHelper->WaitForIdle();
        }

        void ScrollTo(xaml_controls::ScrollViewer^ viewer, double horizontal, double vertical)
        {
            RunOnUIThread([&]()
            {
                viewer->ChangeView(horizontal, vertical, nullptr, true /*disableAnimation*/);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        const unsigned int c_pagingItemCount = 100;
        const double c_pagingItemSize = 50.0;
        const double c_pagingViewportSize = 300.0;

        // A ListView of c_pagingItemCount 50x50 items inside an outer 300x300 ScrollViewer named 'outer'. When the list is
        // not given a size along the scrolling direction it is laid out at its full extent, so its own ScrollViewer cannot
        // scroll and only the outer ScrollViewer decides which items are on screen.
        Scene LoadInOuterScrollViewer(bool horizontal, const std::wstring& listSize, xaml_controls::ScrollViewer^* outer)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));
            auto items = ItemsCoverage::MakeStrings(c_pagingItemCount);
            const std::wstring outerScrolling = horizontal
                ? L"HorizontalScrollMode='Enabled' HorizontalScrollBarVisibility='Auto' VerticalScrollMode='Disabled' VerticalScrollBarVisibility='Disabled'"
                : L"HorizontalScrollMode='Disabled' HorizontalScrollBarVisibility='Disabled' VerticalScrollMode='Enabled' VerticalScrollBarVisibility='Auto'";
            const std::wstring listScrolling = horizontal
                ? L"ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'"
                : L"";
            auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
                L"  <ScrollViewer x:Name='outer' Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top' ") + outerScrolling + L">"
                L"    <StackPanel Orientation='" + (horizontal ? L"Horizontal" : L"Vertical") + L"'>"
                L"      <ListView x:Name='list' HorizontalAlignment='Left' VerticalAlignment='Top' Padding='0' BorderThickness='0' " + listScrolling + L" " + listSize + L">"
                L"        <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"          <Setter Property='Width' Value='50'/><Setter Property='Height' Value='50'/><Setter Property='MinWidth' Value='0'/><Setter Property='MinHeight' Value='0'/>"
                L"          <Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"        </Style></ListView.ItemContainerStyle>"
                L"        <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"        <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel Orientation='" + (horizontal ? L"Horizontal" : L"Vertical") + L"'/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"      </ListView>"
                L"    </StackPanel>"
                L"  </ScrollViewer>"
                L"</Grid>").c_str()),
                [items](xaml::FrameworkElement^ root)
                {
                    safe_cast<xaml_controls::ListView^>(root->FindName(L"list"))->ItemsSource = items;
                });
            auto scene = Finish(root);
            *outer = nullptr;
            if (scene.list)
            {
                RunOnUIThread([&]() { *outer = safe_cast<xaml_controls::ScrollViewer^>(root->FindName(L"outer")); });
            }
            return scene;
        }

        double ScrollOffset(xaml_controls::ScrollViewer^ viewer, bool horizontal)
        {
            double offset = 0;
            RunOnUIThread([&]() { offset = horizontal ? viewer->HorizontalOffset : viewer->VerticalOffset; });
            return offset;
        }

        // The item Page Down / Page Up should focus when the items of size c_pagingItemSize that are on screen are the ones
        // inside [offset, offset + c_pagingViewportSize): the last (first) fully visible item, or, if the source already is
        // that item, the last (first) fully visible item one page further, moving at least one item.
        int ExpectedPageTarget(int source, bool pageDown, double offset)
        {
            const int last = static_cast<int>(c_pagingItemCount) - 1;
            const double epsilon = 0.01;
            if (pageDown)
            {
                const int lastVisible = (std::min)(last, static_cast<int>(std::floor((offset + c_pagingViewportSize) / c_pagingItemSize + epsilon)) - 1);
                if (source < lastVisible || source == last)
                {
                    return (std::max)(source, lastVisible);
                }
                const int nextPageLastVisible = (std::min)(last, static_cast<int>(std::floor((offset + 2 * c_pagingViewportSize) / c_pagingItemSize + epsilon)) - 1);
                return (std::max)(source + 1, nextPageLastVisible);
            }

            const int firstVisible = (std::max)(0, static_cast<int>(std::ceil(offset / c_pagingItemSize - epsilon)));
            if (source > firstVisible || source == 0)
            {
                return (std::min)(source, firstVisible);
            }
            const int previousPageFirstVisible = (std::max)(0, static_cast<int>(std::ceil((offset - c_pagingViewportSize) / c_pagingItemSize - epsilon)));
            return (std::min)(source - 1, previousPageFirstVisible);
        }

        // Presses Page Down / Page Up on the focused item and checks that focus moved by one page of what 'viewer' shows.
        void PressAndCheckPage(xaml_controls::ListView^ list, xaml_controls::ScrollViewer^ viewer, bool horizontal, bool pageDown)
        {
            const int source = FocusedIndex(list);
            const double offset = ScrollOffset(viewer, horizontal);
            const int expected = ExpectedPageTarget(source, pageDown, offset);
            LOG_OUTPUT(L"%s from item %d with the viewport at %.1f: expecting item %d", pageDown ? L"PageDown" : L"PageUp", source, offset, expected);
            PressAndCheck(list, pageDown, expected);
        }
    }

    bool ModernPanelGroupedInteractionIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ModernPanelGroupedInteractionIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ModernPanelGroupedInteractionIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ModernPanelGroupedInteractionIntegrationTests::GroupedInsertionIndexesRejectPointsInEmptyGroup()
    {
        TestCleanupWrapper cleanup;
        auto groups = ItemsCoverage::MakeGroups({ { L"a0", L"a1", L"a2" }, {}, { L"c0", L"c1", L"c2" }, {} });
        auto scene = LoadGrouped(groups, L"Width='300' Height='500'", L"<ItemsStackPanel/>",
            L"<Setter Property='Height' Value='40'/>", L"<Setter Property='Height' Value='30'/>", false);
        if (!scene.list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(scene.panel));
            auto headerB = FindHeader(scene.list, groups->GetAt(1));
            auto headerC = FindHeader(scene.list, groups->GetAt(2));
            VERIFY_IS_NOT_NULL(headerB);
            VERIFY_IS_NOT_NULL(headerC);
            if (!headerB || !headerC)
            {
                return;
            }
            const auto b = ItemsCoverage::Origin(headerB, scene.panel);
            const auto c = ItemsCoverage::Origin(headerC, scene.panel);
            LOG_OUTPUT(L"Header B at (%.1f, %.1f), header C at (%.1f, %.1f)", b.X, b.Y, c.X, c.Y);
            // The empty group's header sits right above group C's header.
            VERIFY_IS_LESS_THAN(std::abs(c.Y - b.Y - 30.0f), 0.5f);

            VerifyInsertionNotImplemented(scene.panel, wf::Point(b.X + 5, b.Y));            // top edge of header B
            VerifyInsertionNotImplemented(scene.panel, wf::Point(b.X + 150, b.Y + 15));     // middle
            VerifyInsertionNotImplemented(scene.panel, wf::Point(b.X + 290, c.Y - 0.5f));   // just above header C

            // The last group is empty too: a point on its header is in that (empty) group, not in group C above it.
            auto headerD = FindHeader(scene.list, groups->GetAt(3));
            VERIFY_IS_NOT_NULL(headerD);
            if (headerD)
            {
                const auto d = ItemsCoverage::Origin(headerD, scene.panel);
                LOG_OUTPUT(L"Header D at (%.1f, %.1f)", d.X, d.Y);
                VERIFY_IS_GREATER_THAN(d.Y, c.Y);
                VerifyInsertionNotImplemented(scene.panel, wf::Point(d.X + 150, d.Y + 15));
            }
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::HorizontalGroupedInsertionIndexesUseXAxisForEmptyGroup()
    {
        TestCleanupWrapper cleanup;
        auto groups = ItemsCoverage::MakeGroups({ { L"a0", L"a1" }, {}, { L"c0", L"c1" } });
        auto scene = LoadGrouped(groups,
            L"Width='500' Height='200' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' "
            L"ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'",
            L"<ItemsStackPanel Orientation='Horizontal'/>",
            L"<Setter Property='Width' Value='40'/><Setter Property='Height' Value='100'/>",
            L"<Setter Property='Width' Value='60'/><Setter Property='Height' Value='30'/>", false);
        if (!scene.list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto headerB = FindHeader(scene.list, groups->GetAt(1));
            auto headerC = FindHeader(scene.list, groups->GetAt(2));
            VERIFY_IS_NOT_NULL(headerB);
            VERIFY_IS_NOT_NULL(headerC);
            if (!headerB || !headerC)
            {
                return;
            }
            const auto b = ItemsCoverage::Origin(headerB, scene.panel);
            const auto c = ItemsCoverage::Origin(headerC, scene.panel);
            LOG_OUTPUT(L"Header B at (%.1f, %.1f), header C at (%.1f, %.1f)", b.X, b.Y, c.X, c.Y);
            VERIFY_IS_GREATER_THAN(c.X, b.X);

            // Only X selects the group: every Y within the empty group's column is inside group B.
            VerifyInsertionNotImplemented(scene.panel, wf::Point(b.X, b.Y + 5));
            VerifyInsertionNotImplemented(scene.panel, wf::Point(b.X + 10, b.Y + 120));
            VerifyInsertionNotImplemented(scene.panel, wf::Point(c.X - 0.5f, 1));
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::UngroupedInsertionIndexesAtListEdges()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlat(5, L"Height='400'", L"<ItemsStackPanel/>", L"40");
        if (!scene.list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            float top[5] = {};
            for (int i = 0; i < 5; ++i)
            {
                auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(container);
                if (!container)
                {
                    return;
                }
                top[i] = ItemsCoverage::Origin(container, scene.panel).Y;
            }
            VERIFY_IS_LESS_THAN(std::abs(top[4] - top[0] - 160.0f), 0.5f);

            VerifyInsertion(scene.panel, wf::Point(150, top[0] - 10), -1, 0);   // above the first item
            VerifyInsertion(scene.panel, wf::Point(150, top[0] + 10), -1, 0);   // leading half of the first item
            VerifyInsertion(scene.panel, wf::Point(150, top[0] + 20), 0, 1);    // exactly at the first item's middle
            VerifyInsertion(scene.panel, wf::Point(150, top[2] + 10), 1, 2);    // leading half of item 2
            VerifyInsertion(scene.panel, wf::Point(150, top[2] + 30), 2, 3);    // trailing half of item 2
            VerifyInsertionFirst(scene.panel, wf::Point(150, top[3] + 30), 3);  // trailing half of the second-to-last item
            VerifyInsertionFirst(scene.panel, wf::Point(150, top[4] + 60), 4);  // below the last item
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::InsertionIndexesAboveFirstRealizedContainer()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlat(100, L"Height='200'", L"<ItemsStackPanel CacheLength='0'/>", L"40");
        if (!scene.list)
        {
            return;
        }
        ScrollTo(scene.viewer, 0, 2000);

        RunOnUIThread([&]()
        {
            auto panel = safe_cast<xaml_controls::ItemsStackPanel^>(scene.panel);
            const int firstRealized = panel->FirstCacheIndex;
            LOG_OUTPUT(L"Offset %.1f, first cache index %d, first visible index %d", scene.viewer->VerticalOffset, firstRealized, panel->FirstVisibleIndex);
            VERIFY_IS_GREATER_THAN(firstRealized, 0);
            VERIFY_IS_NULL(scene.list->ContainerFromIndex(firstRealized - 1));
            auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(firstRealized));
            VERIFY_IS_NOT_NULL(container);
            if (!container || firstRealized <= 0)
            {
                return;
            }
            const float containerTop = ItemsCoverage::Origin(container, scene.panel).Y;
            VerifyInsertion(scene.panel, wf::Point(150, containerTop - 20), firstRealized - 1, firstRealized);
            VerifyInsertion(scene.panel, wf::Point(150, containerTop + 30), firstRealized, firstRealized + 1);
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::NegativeCacheLengthIsRejected()
    {
        TestCleanupWrapper cleanup;
        // Window content is loaded first: cleanup waits for a layout tick, which never comes without content.
        if (!ItemsCoverage::LoadContent(L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='100' Height='100'/>"))
        {
            return;
        }
        RunOnUIThread([&]()
        {
            auto stackPanel = ref new xaml_controls::ItemsStackPanel();
            auto wrapGrid = ref new xaml_controls::ItemsWrapGrid();

            HRESULT result = S_OK;
            try { stackPanel->CacheLength = -1.0; } catch (Platform::Exception^ e) { result = e->HResult; }
            VERIFY_ARE_EQUAL(E_INVALIDARG, result);
            result = S_OK;
            try { wrapGrid->CacheLength = -0.5; } catch (Platform::Exception^ e) { result = e->HResult; }
            VERIFY_ARE_EQUAL(E_INVALIDARG, result);

            // Zero and fractional lengths are valid.
            stackPanel->CacheLength = 0.0;
            VERIFY_ARE_EQUAL(0.0, stackPanel->CacheLength);
            stackPanel->CacheLength = 2.5;
            VERIFY_ARE_EQUAL(2.5, stackPanel->CacheLength);
            wrapGrid->CacheLength = 0.0;
            VERIFY_ARE_EQUAL(0.0, wrapGrid->CacheLength);
            wrapGrid->CacheLength = 1.5;
            VERIFY_ARE_EQUAL(1.5, wrapGrid->CacheLength);
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::PageKeysWithItemsTallerThanViewportMoveOneItem()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlat(4, L"Height='300'", L"<ItemsStackPanel/>", L"900");
        if (!scene.list)
        {
            return;
        }
        FocusItem(scene.list, 0);
        if (FocusedIndex(scene.list) != 0)
        {
            VERIFY_FAIL(L"Item 0 could not be focused.");
            return;
        }

        PressAndCheck(scene.list, false, 0);   // PageUp on the first item stays there.
        PressAndCheck(scene.list, true, 1);
        PressAndCheck(scene.list, true, 2);
        PressAndCheck(scene.list, true, 3);
        PressAndCheck(scene.list, true, 3);    // PageDown on the last item stays there.
        PressAndCheck(scene.list, false, 2);

        // PageUp while only the bottom part of the focused tall item is in view: after scrolling up by one page that item
        // is still the only one in view, so focus still moves exactly one item up.
        FocusItem(scene.list, 3);
        double scrollable = 0;
        RunOnUIThread([&]() { scrollable = scene.viewer->ScrollableHeight; });
        ScrollTo(scene.viewer, 0, scrollable);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Vertical offset %.1f of %.1f", scene.viewer->VerticalOffset, scrollable);
            VERIFY_IS_GREATER_THAN(scene.viewer->VerticalOffset, 3 * 900.0 + 300.0);
        });
        VERIFY_ARE_EQUAL(3, FocusedIndex(scene.list));
        PressAndCheck(scene.list, false, 2);
    }

    void ModernPanelGroupedInteractionIntegrationTests::PageDownFromOffscreenFocusedItemPagesFromThatItem()
    {
        TestCleanupWrapper cleanup;
        {
            auto scene = LoadFlat(100, L"Height='300'", L"<ItemsStackPanel/>", L"50");
            if (!scene.list)
            {
                return;
            }
            FocusItem(scene.list, 0);
            VERIFY_ARE_EQUAL(0, FocusedIndex(scene.list));
            ScrollTo(scene.viewer, 0, 2000);
            RunOnUIThread([&]()
            {
                // The focused item is out of view.
                auto container = safe_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(0));
                VERIFY_IS_LESS_THAN(ItemsCoverage::Origin(container, scene.viewer).Y, -1000.0f);
            });

            // Item 0 is aligned to the top and a 300px page later items 6..11 are fully visible.
            PressAndCheck(scene.list, true, 11);
        }

        {
            // With a tall footer, paging from the (scrolled away) last item lands in the footer: the last item keeps focus.
            auto scene = LoadFlat(100, L"Height='300'", L"<ItemsStackPanel/>", L"50",
                L"<ListView.Footer><Border Height='1000' Width='100' Background='Transparent'/></ListView.Footer>");
            if (!scene.list)
            {
                return;
            }
            FocusItem(scene.list, 99);
            VERIFY_ARE_EQUAL(99, FocusedIndex(scene.list));
            ScrollTo(scene.viewer, 0, 0);
            PressAndCheck(scene.list, true, 99);
        }
    }

    void ModernPanelGroupedInteractionIntegrationTests::PageKeysInFullHeightListInsideScrollViewerMoveOneVisiblePage()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ outer = nullptr;
        auto scene = LoadInOuterScrollViewer(false /*horizontal*/, L"", &outer);
        if (!scene.list || !outer)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            // The list is laid out at its full height, so its own ScrollViewer has nothing to scroll.
            LOG_OUTPUT(L"List height %.1f, list scrollable height %.1f, outer viewport %.1f", scene.list->ActualHeight, scene.viewer->ScrollableHeight, outer->ViewportHeight);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.list->ActualHeight, c_pagingItemCount * c_pagingItemSize);
            VERIFY_ARE_EQUAL(0.0, scene.viewer->ScrollableHeight);
            VERIFY_ARE_EQUAL(c_pagingViewportSize, outer->ViewportHeight);
        });

        FocusItem(scene.list, 2);
        VERIFY_ARE_EQUAL(2, FocusedIndex(scene.list));
        VERIFY_ARE_EQUAL(0.0, ScrollOffset(outer, false));

        PressAndCheck(scene.list, true, 5);    // Items 0..5 are on screen: PageDown goes to item 5, not to the last item.
        PressAndCheckPage(scene.list, outer, false, true);    // From the last item on screen: one page further.
        PressAndCheckPage(scene.list, outer, false, false);   // Back to the first item on screen.

        FocusItem(scene.list, 60);
        VERIFY_ARE_EQUAL(60, FocusedIndex(scene.list));
        VERIFY_IS_GREATER_THAN(ScrollOffset(outer, false), 2000.0);
        PressAndCheckPage(scene.list, outer, false, false);   // PageUp from item 60 stays near it, it does not go to item 0.
        PressAndCheckPage(scene.list, outer, false, false);
        PressAndCheckPage(scene.list, outer, false, true);
    }

    void ModernPanelGroupedInteractionIntegrationTests::PageDownFromOffscreenFocusInFullHeightListInsideScrollViewer()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ outer = nullptr;
        auto scene = LoadInOuterScrollViewer(false /*horizontal*/, L"", &outer);
        if (!scene.list || !outer)
        {
            return;
        }
        FocusItem(scene.list, 2);
        VERIFY_ARE_EQUAL(2, FocusedIndex(scene.list));
        ScrollTo(outer, 0, 2000);
        VERIFY_ARE_EQUAL(2000.0, ScrollOffset(outer, false));

        // As in PageDownFromOffscreenFocusedItemPagesFromThatItem: the page starting at the scrolled-away item 2 (100..400)
        // is followed by the page 400..700, whose last fully visible item is 13.
        PressAndCheck(scene.list, true, 13);
    }

    void ModernPanelGroupedInteractionIntegrationTests::PageKeysInSelfScrollingListPartlyHiddenByScrollViewerAreUnchanged()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ outer = nullptr;
        auto scene = LoadInOuterScrollViewer(false /*horizontal*/, L"Height='600'", &outer);
        if (!scene.list || !outer)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            // The outer ScrollViewer shows only the top half of the list, but the list scrolls itself.
            LOG_OUTPUT(L"List height %.1f, list scrollable height %.1f, outer viewport %.1f", scene.list->ActualHeight, scene.viewer->ScrollableHeight, outer->ViewportHeight);
            VERIFY_ARE_EQUAL(600.0, scene.list->ActualHeight);
            VERIFY_IS_GREATER_THAN(scene.viewer->ScrollableHeight, 0.0);
            VERIFY_ARE_EQUAL(c_pagingViewportSize, outer->ViewportHeight);
        });

        FocusItem(scene.list, 2);
        VERIFY_ARE_EQUAL(2, FocusedIndex(scene.list));
        VERIFY_ARE_EQUAL(0.0, ScrollOffset(outer, false));
        VERIFY_ARE_EQUAL(0.0, ScrollOffset(scene.viewer, false));

        // As before: the page is the list's own 600px viewport, whose last fully visible item is 11.
        PressAndCheck(scene.list, true, 11);
    }
    void ModernPanelGroupedInteractionIntegrationTests::PageKeysInFullWidthHorizontalListInsideScrollViewerMoveOneVisiblePage()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ outer = nullptr;
        auto scene = LoadInOuterScrollViewer(true /*horizontal*/, L"", &outer);
        if (!scene.list || !outer)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"List width %.1f, list scrollable width %.1f, outer viewport %.1f", scene.list->ActualWidth, scene.viewer->ScrollableWidth, outer->ViewportWidth);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.list->ActualWidth, c_pagingItemCount * c_pagingItemSize);
            VERIFY_ARE_EQUAL(0.0, scene.viewer->ScrollableWidth);
            VERIFY_ARE_EQUAL(c_pagingViewportSize, outer->ViewportWidth);
        });

        FocusItem(scene.list, 2);
        VERIFY_ARE_EQUAL(2, FocusedIndex(scene.list));
        VERIFY_ARE_EQUAL(0.0, ScrollOffset(outer, true));

        PressAndCheck(scene.list, true, 5);
        PressAndCheckPage(scene.list, outer, true, true);
        PressAndCheckPage(scene.list, outer, true, false);
    }

    void ModernPanelGroupedInteractionIntegrationTests::PageKeysInFixedHeightListInsideScrollViewerAreUnchanged()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ outer = nullptr;
        auto scene = LoadInOuterScrollViewer(false /*horizontal*/, L"Height='300'", &outer);
        if (!scene.list || !outer)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            // The list fills the outer viewport and scrolls itself; the outer ScrollViewer does not hide any of it.
            LOG_OUTPUT(L"List height %.1f, list scrollable height %.1f, outer scrollable height %.1f", scene.list->ActualHeight, scene.viewer->ScrollableHeight, outer->ScrollableHeight);
            VERIFY_ARE_EQUAL(c_pagingViewportSize, scene.list->ActualHeight);
            VERIFY_IS_GREATER_THAN(scene.viewer->ScrollableHeight, 0.0);
            VERIFY_ARE_EQUAL(0.0, outer->ScrollableHeight);
        });

        FocusItem(scene.list, 2);
        VERIFY_ARE_EQUAL(2, FocusedIndex(scene.list));
        VERIFY_ARE_EQUAL(0.0, ScrollOffset(scene.viewer, false));

        PressAndCheck(scene.list, true, 5);
        PressAndCheck(scene.list, true, 11);
        PressAndCheckPage(scene.list, scene.viewer, false, false);
        PressAndCheckPage(scene.list, scene.viewer, false, false);
    }

    void ModernPanelGroupedInteractionIntegrationTests::GroupHeaderTemplateChangeAndItemsPanelSwapRefreshGroupedList()
    {
        TestCleanupWrapper cleanup;
        auto groups = ItemsCoverage::MakeGroups({ { L"a0", L"a1", L"a2" }, { L"b0", L"b1" }, { L"c0", L"c1", L"c2" } });
        auto scene = LoadGrouped(groups, L"Width='300' Height='500'", L"<ItemsStackPanel/>",
            L"<Setter Property='Height' Value='40'/>", L"<Setter Property='Height' Value='30'/>", false);
        if (!scene.list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto newTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate " ITEMS_COVERAGE_XMLNS L"><Border Tag='new' Height='30' Width='100' Background='Transparent'/></DataTemplate>"));
            scene.list->GroupStyle->GetAt(0)->HeaderTemplate = newTemplate;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (unsigned int g = 0; g < groups->Size; ++g)
            {
                auto header = FindHeader(scene.list, groups->GetAt(g));
                VERIFY_IS_NOT_NULL(header);
                if (header)
                {
                    auto templateRoot = dynamic_cast<xaml_controls::Border^>(header->ContentTemplateRoot);
                    VERIFY_IS_NOT_NULL(templateRoot);
                    if (templateRoot)
                    {
                        VERIFY_ARE_EQUAL(std::wstring(L"new"), ItemsCoverage::Text(templateRoot->Tag));
                    }
                }
            }

            scene.list->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(xaml_markup::XamlReader::Load(
                L"<ItemsPanelTemplate " ITEMS_COVERAGE_XMLNS L"><ItemsWrapGrid Orientation='Horizontal'/></ItemsPanelTemplate>"));
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::Panel^ newPanel = nullptr;
        RunOnUIThread([&]()
        {
            newPanel = scene.list->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsWrapGrid^>(newPanel));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(newPanel, scene.panel));
            auto header = FindHeader(scene.list, groups->GetAt(1));
            VERIFY_IS_NOT_NULL(header);
            if (header)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(header), newPanel));
            }

            auto groupD = ref new Platform::Collections::Vector<Platform::Object^>();
            groupD->Append(L"d0");
            groupD->Append(L"d1");
            groups->Append(groupD);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(10u, scene.list->Items->Size);
            auto header = FindHeader(scene.list, groups->GetAt(3));
            VERIFY_IS_NOT_NULL(header);
            if (header)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(header), newPanel));
            }
            VERIFY_IS_NOT_NULL(scene.list->ContainerFromIndex(9));
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::ScrollingPastHiddenEmptyGroupsSkipsTheirHeaders()
    {
        TestCleanupWrapper cleanup;
        // 40 groups: even groups are empty, odd groups have 5 items (100 items in total).
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int g = 0; g < 40; ++g)
        {
            auto group = ref new Platform::Collections::Vector<Platform::Object^>();
            if (g % 2 == 1)
            {
                for (int i = 0; i < 5; ++i)
                {
                    group->Append(ref new Platform::String((L"g" + std::to_wstring(g) + L"i" + std::to_wstring(i)).c_str()));
                }
            }
            groups->Append(group);
        }
        auto scene = LoadGrouped(groups, L"Width='300' Height='300'", L"<ItemsStackPanel CacheLength='0'/>",
            L"<Setter Property='Height' Value='40'/>", L"<Setter Property='Height' Value='30'/>", true);
        if (!scene.list)
        {
            return;
        }

        // A header takes layout space when its layout slot is non-empty and it is visible. Containers the panel keeps
        // for recycling may still hold an old group, so only headers whose slot intersects the viewport count as shown.
        auto verifyVisibleHeaders = [&]()
        {
            RunOnUIThread([&]()
            {
                auto candidates = ref new Platform::Collections::Vector<xaml::FrameworkElement^>();
                TreeHelper::GetVisualChildrenByType<xaml::FrameworkElement>(scene.panel, candidates);
                const double top = scene.viewer->VerticalOffset;
                const double bottom = top + scene.viewer->ViewportHeight;
                int shown = 0;
                for (xaml::FrameworkElement^ element : candidates)
                {
                    auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(element);
                    if (!header || header->Visibility != xaml::Visibility::Visible ||
                        !ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(header), scene.panel))
                    {
                        continue;
                    }
                    const auto slot = xaml_primitives::LayoutInformation::GetLayoutSlot(header);
                    if (slot.Height > 0 && slot.Y + slot.Height > top && slot.Y < bottom)
                    {
                        ++shown;
                        LOG_OUTPUT(L"Header slot y=%.1f h=%.1f, group size %d", slot.Y, slot.Height, GroupSizeOf(header));
                        VERIFY_IS_GREATER_THAN(GroupSizeOf(header), 0);
                    }
                }
                VERIFY_IS_GREATER_THAN(shown, 0);
            });
        };

        // 20 non-empty groups of a 30px header and 5 x 40px items; the 20 hidden empty groups take no space
        // (their 30px headers would add 600px).
        double scrollable = 0;
        RunOnUIThread([&]() { scrollable = scene.viewer->ScrollableHeight; });
        LOG_OUTPUT(L"Scrollable height %.1f (expected about %.1f)", scrollable, 20 * (30.0 + 5 * 40.0) - 300.0);
        VERIFY_IS_GREATER_THAN(scrollable, 1000.0);
        int steps = 0;
        for (double offset = 0; offset <= scrollable + 299 && steps < 60; offset += 300, ++steps)
        {
            ScrollTo(scene.viewer, 0, (std::min)(offset, scrollable));
            verifyVisibleHeaders();
        }
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN(std::abs(scene.viewer->VerticalOffset - scrollable), 1.0);
            VERIFY_IS_NOT_NULL(scene.list->ContainerFromIndex(99));
        });

        for (double offset = scrollable; offset > 0 && steps < 120; offset -= 300, ++steps)
        {
            ScrollTo(scene.viewer, 0, offset);
            verifyVisibleHeaders();
        }
        ScrollTo(scene.viewer, 0, 0);
        RunOnUIThread([&]()
        {
            // Once every group was realized the extent is exact: hidden empty groups add nothing.
            const double finalScrollable = scene.viewer->ScrollableHeight;
            LOG_OUTPUT(L"Final scrollable height %.1f", finalScrollable);
            VERIFY_IS_LESS_THAN(std::abs(finalScrollable - (20 * (30.0 + 5 * 40.0) - 300.0)), 2.0);

            VERIFY_IS_NOT_NULL(scene.list->ContainerFromIndex(0));
            // The first shown header belongs to the first non-empty group, at the top of the list.
            auto first = FindHeader(scene.list, groups->GetAt(1));
            VERIFY_IS_NOT_NULL(first);
            if (first)
            {
                VERIFY_IS_LESS_THAN(std::abs(xaml_primitives::LayoutInformation::GetLayoutSlot(first).Y), 0.5);
            }
            // A header container that still holds the empty group (for example one kept for recycling) is not in view.
            auto hidden = FindHeader(scene.list, groups->GetAt(0));
            if (hidden)
            {
                const auto slot = xaml_primitives::LayoutInformation::GetLayoutSlot(hidden);
                LOG_OUTPUT(L"Empty group 0 header: visibility %d, slot y=%.1f h=%.1f", static_cast<int>(hidden->Visibility), slot.Y, slot.Height);
                VERIFY_IS_TRUE(hidden->Visibility != xaml::Visibility::Visible || slot.Height == 0 || slot.Y + slot.Height <= 0 || slot.Y >= scene.viewer->ViewportHeight);
            }
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::HorizontalGroupedListKeepsItemsInViewWhenGroupInsertedBefore()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int g = 0; g < 20; ++g)
        {
            auto group = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 5; ++i)
            {
                group->Append(ref new Platform::String((L"g" + std::to_wstring(g) + L"i" + std::to_wstring(i)).c_str()));
            }
            groups->Append(group);
        }
        auto scene = LoadGrouped(groups,
            L"Width='400' Height='200' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' "
            L"ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'",
            L"<ItemsStackPanel Orientation='Horizontal' GroupPadding='20,0,20,0' ItemsUpdatingScrollMode='KeepItemsInView'/>",
            L"<Setter Property='Width' Value='40'/><Setter Property='Height' Value='100'/>",
            L"<Setter Property='Height' Value='30'/>", false);
        if (!scene.list)
        {
            return;
        }
        ScrollTo(scene.viewer, 2000, 0);

        int firstVisible = -1;
        RunOnUIThread([&]()
        {
            firstVisible = safe_cast<xaml_controls::ItemsStackPanel^>(scene.panel)->FirstVisibleIndex;
            LOG_OUTPUT(L"First visible index %d at offset %.1f", firstVisible, scene.viewer->HorizontalOffset);
            VERIFY_IS_GREATER_THAN(firstVisible, 10);

            auto inserted = ref new Platform::Collections::Vector<Platform::Object^>();
            inserted->Append(L"n0");
            inserted->Append(L"n1");
            groups->InsertAt(0, inserted);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const int after = safe_cast<xaml_controls::ItemsStackPanel^>(scene.panel)->FirstVisibleIndex;
            LOG_OUTPUT(L"First visible index after inserting a group: %d", after);
            VERIFY_ARE_EQUAL(firstVisible + 2, after);
            groups->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const int after = safe_cast<xaml_controls::ItemsStackPanel^>(scene.panel)->FirstVisibleIndex;
            LOG_OUTPUT(L"First visible index after removing it: %d", after);
            VERIFY_ARE_EQUAL(firstVisible, after);
        });
    }

    void ModernPanelGroupedInteractionIntegrationTests::HeaderHeightChangeWhileScrolledShiftsItemsByTheChange()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlat(100, L"Height='300'", L"<ItemsStackPanel ItemsUpdatingScrollMode='KeepItemsInView'/>", L"40",
            L"    <ListView.Header><Border x:Name='header' Height='50' Background='Gray'/></ListView.Header>");
        if (!scene.list)
        {
            return;
        }
        ScrollTo(scene.viewer, 0, 1050);

        xaml::FrameworkElement^ header = nullptr;
        int firstVisible = -1;
        double itemTop = 0;
        double offset = 0;
        RunOnUIThread([&]()
        {
            header = safe_cast<xaml::FrameworkElement^>(scene.root->FindName(L"header"));
            firstVisible = safe_cast<xaml_controls::ItemsStackPanel^>(scene.panel)->FirstVisibleIndex;
            auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(firstVisible));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                itemTop = ItemsCoverage::Origin(container, scene.viewer).Y;
            }
            offset = scene.viewer->VerticalOffset;
            LOG_OUTPUT(L"First visible index %d at %.1f, offset %.1f", firstVisible, itemTop, offset);
            VERIFY_IS_GREATER_THAN(firstVisible, 10);
        });
        if (!header || firstVisible < 0)
        {
            return;
        }

        // The list header above the viewport grows: the header is part of the scrolled content, so the items in view move
        // down by exactly the growth. Shrinking it back restores the original first visible item and position.
        for (const double height : { 150.0, 50.0 })
        {
            RunOnUIThread([&]() { header->Height = height; });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const int after = safe_cast<xaml_controls::ItemsStackPanel^>(scene.panel)->FirstVisibleIndex;
                auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(firstVisible));
                VERIFY_IS_NOT_NULL(container);
                const double top = container ? ItemsCoverage::Origin(container, scene.viewer).Y : -1000.0;
                LOG_OUTPUT(L"Header %.0f: first visible index %d, item %d at %.1f, offset %.1f", height, after, firstVisible, top, scene.viewer->VerticalOffset);
                VERIFY_IS_LESS_THAN(std::abs(top - (itemTop + height - 50.0)), 1.0);
                if (height == 50.0)
                {
                    VERIFY_ARE_EQUAL(firstVisible, after);
                    VERIFY_IS_LESS_THAN(std::abs(scene.viewer->VerticalOffset - offset), 1.0);
                }
                else
                {
                    VERIFY_IS_LESS_THAN(after, firstVisible);
                }
            });
        }
    }

} } } } } }
