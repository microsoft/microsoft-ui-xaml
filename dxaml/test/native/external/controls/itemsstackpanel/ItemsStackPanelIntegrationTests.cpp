// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsStackPanelIntegrationTests.h"

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#include <ItemsControlHelper.h>
#include <PanelsHelper.h>
#include <FocusTestHelper.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <ItemsCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    bool ItemsStackPanelIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsStackPanelIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsStackPanelIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ItemsStackPanelIntegrationTests::CanInstantiate()
    {
        TestCleanupWrapper cleanup;
        Generic::DependencyObjectTests<xaml_controls::ItemsStackPanel>::CanInstantiate();
    }

    void ItemsStackPanelIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        TestCleanupWrapper cleanup;
        Generic::FrameworkElementTests<xaml_controls::ItemsControl>::CanEnterAndLeaveLiveTree(PanelsHelper::CreateItemsControlWithPanel<ItemsControl, xaml_controls::ItemsStackPanel>());
    }

    void ItemsStackPanelIntegrationTests::CanStackItemsHorizontally()
    {
        TestCleanupWrapper cleanup;
        auto itemsControl = PanelsHelper::AddItemsControlWithPanel<ItemsControl, xaml_controls::ItemsStackPanel>(s_itemCount, L"Orientation='Horizontal'");
        auto expectedPositions = ref new Platform::Collections::Vector<wf::Point>();

        for (int i = 0; i < s_itemCount; i++)
        {
            expectedPositions->Append(wf::Point(100.0f * i, 100.0f));
        }

        PanelsHelper::VerifyItemPositions(itemsControl, expectedPositions);
    }

    void ItemsStackPanelIntegrationTests::CanStackItemsVertically()
    {
        TestCleanupWrapper cleanup;
        auto itemsControl = PanelsHelper::AddItemsControlWithPanel<ItemsControl, xaml_controls::ItemsStackPanel>(s_itemCount, L"Orientation='Vertical'");
        auto expectedPositions = ref new Platform::Collections::Vector<wf::Point>();

        for (int i = 0; i < s_itemCount; i++)
        {
            expectedPositions->Append(wf::Point(100.0f, 100.0f * i));
        }

        PanelsHelper::VerifyItemPositions(itemsControl, expectedPositions);
    }

    namespace
    {
        // A chat-style ListView: ItemsStackPanel with KeepLastItemInView, item heights from the item values, and item,
        // header, footer and padding sizes in thirds of a pixel with layout rounding off. The panel then lays out with
        // float positions that are not exactly representable, so its arithmetic leaves rounding noise.
        struct KeepLastItemInViewScene
        {
            xaml::FrameworkElement^ root = nullptr;
            xaml_controls::ListView^ list = nullptr;
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        };

        KeepLastItemInViewScene LoadKeepLastItemInViewList(Platform::Collections::Vector<Platform::Object^>^ items)
        {
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 700), 1.0f);

            KeepLastItemInViewScene scene;
            scene.root = ItemsCoverage::LoadContent(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" UseLayoutRounding='False' VerticalAlignment='Top'>"
                L"  <ListView x:Name='list' Height='499' Padding='0,1,0,6' SelectionMode='None' VerticalAlignment='Top' UseLayoutRounding='False'>"
                L"    <ListView.Header><Border Height='22.333333333333332'/></ListView.Header>"
                L"    <ListView.Footer><Border Height='2'/></ListView.Footer>"
                L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='MinHeight' Value='0'/><Setter Property='UseLayoutRounding' Value='False'/></Style></ListView.ItemContainerStyle>"
                L"    <ListView.ItemTemplate><DataTemplate><Border Height='{Binding}' UseLayoutRounding='False' Background='Gray'/></DataTemplate></ListView.ItemTemplate>"
                L"    <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel VerticalAlignment='Bottom' ItemsUpdatingScrollMode='KeepLastItemInView' UseLayoutRounding='False'/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"  </ListView>"
                L"</Grid>",
                [items](xaml::FrameworkElement^ r)
                {
                    safe_cast<xaml_controls::ListView^>(r->FindName(L"list"))->ItemsSource = items;
                });
            if (scene.root)
            {
                RunOnUIThread([&]()
                {
                    scene.list = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"list"));
                    scene.scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
                    VERIFY_IS_NOT_NULL(scene.scrollViewer);
                });
            }
            return scene;
        }

        // Runs the action on the UI thread, records every offset the ScrollViewer moves through, and verifies that none
        // of the moves is sub-pixel float noise and that the list ends scrolled to its end. Each noise move is pushed by
        // the panel, re-invalidates its measure, and if every new layout pass produces new noise, layout never settles
        // and fails with a layout cycle (#11128).
        void VerifyNoSubPixelOffsetMoves(const KeepLastItemInViewScene& scene, const std::function<void()>& action)
        {
            auto offsets = std::make_shared<std::vector<double>>();
            auto viewChangingRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanging);
            RunOnUIThread([&]()
            {
                viewChangingRegistration.Attach(scene.scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
                    [offsets](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^ args)
                    {
                        offsets->push_back(args->NextView->VerticalOffset);
                    }));

                action();
                scene.list->UpdateLayout();
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                int subPixelMoves = 0;
                for (size_t i = 0; i < offsets->size(); ++i)
                {
                    const bool subPixel = i > 0 && (*offsets)[i] != (*offsets)[i - 1] && std::abs((*offsets)[i] - (*offsets)[i - 1]) < 0.01;
                    subPixelMoves += subPixel ? 1 : 0;
                    LOG_OUTPUT(L"ViewChanging offset %u: %.6f%s", static_cast<unsigned int>(i), (*offsets)[i], subPixel ? L" (sub-pixel move)" : L"");
                }
                LOG_OUTPUT(L"Final offset %.6f of %.6f.", scene.scrollViewer->VerticalOffset, scene.scrollViewer->ScrollableHeight);

                VERIFY_ARE_EQUAL(0, subPixelMoves, L"The panel must not move the ScrollViewer by float rounding noise.");
                VERIFY_IS_TRUE(std::abs(scene.scrollViewer->VerticalOffset - scene.scrollViewer->ScrollableHeight) < 0.01, L"The list ends scrolled to its end.");
            });
        }
    }

    void ItemsStackPanelIntegrationTests::KeepLastItemInViewAppendAtEndDoesNotBounceOffsetBySubPixels()
    {
        TestCleanupWrapper cleanup;

        const double third = 1.0 / 3.0;
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (double height : { 48.0, 66.0, 33.0, 108.0, 20.0 + 130 * third, 20.0 + 5 * third, 20.0 + 262 * third, 45.0 })
        {
            items->Append(height);
        }

        auto scene = LoadKeepLastItemInViewList(items);
        if (!scene.root)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Scrollable height: %.6f. Scrolling to just above the end.", scene.scrollViewer->ScrollableHeight);
            scene.scrollViewer->ChangeView(nullptr, scene.scrollViewer->ScrollableHeight - 0.1, nullptr, true);
            scene.list->UpdateLayout();
        });
        TestServices::WindowHelper->WaitForIdle();

        // CorrectForEstimationErrors used to apply the noise left on item 0 after the tracked layout.
        VerifyNoSubPixelOffsetMoves(scene, [&]()
        {
            LOG_OUTPUT(L"Offset %.6f of %.6f. Appending a message and scrolling to the end, as a chat list does.",
                scene.scrollViewer->VerticalOffset, scene.scrollViewer->ScrollableHeight);
            items->Append(106.0);
            scene.scrollViewer->ChangeView(nullptr, scene.scrollViewer->ScrollableHeight + 1000, nullptr, true);
        });
    }

    void ItemsStackPanelIntegrationTests::KeepLastItemInViewReplaceLastAtEndDoesNotBounceOffsetBySubPixels()
    {
        TestCleanupWrapper cleanup;

        const double third = 1.0 / 3.0;
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (double height : { 48.0, 66.0, 33.0, 108.0, 20.0 + 130 * third, 20.0 + 5 * third, 20.0 + 262 * third, 45.0, 106.0, 20.0 + 185 * third, 32.0, 103.0, 97.0 })
        {
            items->Append(height);
        }

        auto scene = LoadKeepLastItemInViewList(items);
        if (!scene.root)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            scene.scrollViewer->ChangeView(nullptr, scene.scrollViewer->ScrollableHeight + 1000, nullptr, true);
            scene.list->UpdateLayout();
            LOG_OUTPUT(L"Scrolled to the end: offset %.6f of %.6f.", scene.scrollViewer->VerticalOffset, scene.scrollViewer->ScrollableHeight);
        });
        TestServices::WindowHelper->WaitForIdle();

        // TrackLastElement used to scroll by the float difference between two computations of the same panel extent.
        VerifyNoSubPixelOffsetMoves(scene, [&]()
        {
            LOG_OUTPUT(L"Replacing the last message with a shorter one, as a chat list does when a message is edited.");
            items->SetAt(items->Size - 1, 20.0 + 14 * third);
        });
    }

    void ItemsStackPanelIntegrationTests::CacheIsUpdatedDuringScrolling()
    {
        TestCleanupWrapper cleanup;
        auto listView = PanelsHelper::AddItemsControlWithPanel<ListView, xaml_controls::ItemsStackPanel>(s_itemCountForVirtualization, L"Orientation='Vertical'");
        auto itemsWrapGrid = ItemsControlHelper::GetPanelFromItemsControl<xaml_controls::ItemsStackPanel>(listView);
        xaml_controls::Control^ firstContainer = nullptr;

        RunOnUIThread([&]()
        {
            firstContainer = safe_cast<xaml_controls::Control^>(listView->ContainerFromIndex(0));
        });

        FocusTestHelper::EnsureFocus(firstContainer, FocusState::Pointer);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(itemsWrapGrid->FirstVisibleIndex, 0);
            VERIFY_ARE_EQUAL(itemsWrapGrid->LastVisibleIndex, 2);

            VERIFY_ARE_EQUAL(itemsWrapGrid->FirstCacheIndex, 0);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(itemsWrapGrid->LastCacheIndex, 2);
        });

        ItemsControlHelper::ScrollToIndex<ListView, UIElement>(listView, s_itemCountForVirtualization - 1);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(itemsWrapGrid->FirstVisibleIndex, 6);
            VERIFY_ARE_EQUAL(itemsWrapGrid->LastVisibleIndex, 8);

            VERIFY_IS_LESS_THAN_OR_EQUAL(itemsWrapGrid->FirstCacheIndex, 6);
            VERIFY_ARE_EQUAL(itemsWrapGrid->LastCacheIndex, 8);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ItemsStackPanel
