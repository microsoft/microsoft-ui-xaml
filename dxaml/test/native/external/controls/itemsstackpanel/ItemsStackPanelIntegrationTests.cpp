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

    xaml_controls::Grid^ ItemsStackPanelIntegrationTests::AddHorizontallyScrollableListView(const wchar_t* itemContentXaml)
    {
        return AddListView(
            L"ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Visible'",
            L"",
            itemContentXaml);
    }

    xaml_controls::Grid^ ItemsStackPanelIntegrationTests::AddListView(const wchar_t* listViewAttributesXaml, const wchar_t* listViewPropertiesXaml, const wchar_t* itemContentXaml)
    {
        xaml_controls::Grid^ rootPanel = nullptr;

        std::wstring xaml =
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"    <ListView x:Name='listView' Width='300' Height='400' ";
        xaml += listViewAttributesXaml;
        xaml += L">";
        xaml += listViewPropertiesXaml;
        xaml +=
            L"        <ListViewItem>";
        xaml += itemContentXaml;
        xaml +=
            L"        </ListViewItem>"
            L"    </ListView>"
            L"</Grid>";

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(ref new Platform::String(xaml.c_str())));
            VERIFY_IS_NOT_NULL(rootPanel);

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        return rootPanel;
    }

    xaml_controls::ScrollViewer^ ItemsStackPanelIntegrationTests::GetScrollViewer(xaml_controls::Grid^ rootPanel)
    {
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;

        RunOnUIThread([&]()
        {
            auto listView = safe_cast<xaml_controls::ListView^>(rootPanel->FindName(L"listView"));
            auto current = dynamic_cast<FrameworkElement^>(listView->ItemsPanelRoot);

            while (current != nullptr && scrollViewer == nullptr)
            {
                current = dynamic_cast<FrameworkElement^>(xaml_media::VisualTreeHelper::GetParent(current));
                scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(current);
            }

            VERIFY_IS_NOT_NULL(scrollViewer);
        });

        return scrollViewer;
    }

    // The items of a ListView with an ItemsStackPanel are measured in a "non-clipping" tree, in which an element is
    // allowed to have a desired size beyond its available size. The tests below validate that an element with a
    // width bound ends that behavior for its content, without being limited to the viewport itself.

    void ItemsStackPanelIntegrationTests::ContentOfFixedWidthElementIsMeasuredWithinItsWidth()
    {
        TestCleanupWrapper cleanup;

        auto rootPanel = AddHorizontallyScrollableListView(
            L"<Button x:Name='bounded' Width='40' Padding='0'>"
            L"    <TextBlock x:Name='content' Text='This text is much wider than the button it is in' />"
            L"</Button>");

        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"bounded ActualWidth=%f, content DesiredSize.Width=%f", bounded->ActualWidth, content->DesiredSize.Width);

            VERIFY_ARE_EQUAL(bounded->ActualWidth, 40.0);
            VERIFY_IS_GREATER_THAN(content->DesiredSize.Width, 0.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(content->DesiredSize.Width, 40.0f);
        });
    }

    void ItemsStackPanelIntegrationTests::ContentOfFixedWidthElementIsMeasuredWithinItsWidthAfterContentChange()
    {
        TestCleanupWrapper cleanup;

        auto rootPanel = AddHorizontallyScrollableListView(
            L"<Button x:Name='bounded' Width='40' Padding='0'>"
            L"    <TextBlock x:Name='content' Text='a' />"
            L"</Button>");

        float initialDesiredWidth = 0.0f;

        // Changing the text only invalidates the TextBlock, so it is measured again without its ancestors.
        RunOnUIThread([&]()
        {
            auto content = safe_cast<xaml_controls::TextBlock^>(rootPanel->FindName(L"content"));

            initialDesiredWidth = content->DesiredSize.Width;
            VERIFY_IS_LESS_THAN(initialDesiredWidth, 40.0f);

            content->Text = L"This text is much wider than the button it is in";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"bounded ActualWidth=%f, content DesiredSize.Width=%f (initially %f)", bounded->ActualWidth, content->DesiredSize.Width, initialDesiredWidth);

            VERIFY_ARE_EQUAL(bounded->ActualWidth, 40.0);
            VERIFY_IS_GREATER_THAN(content->DesiredSize.Width, initialDesiredWidth);
            VERIFY_IS_LESS_THAN_OR_EQUAL(content->DesiredSize.Width, 40.0f);
        });
    }

    void ItemsStackPanelIntegrationTests::ContentIsMeasuredAgainWhenMaxWidthStopsOrStartsLimitingIt()
    {
        TestCleanupWrapper cleanup;

        // The fixed column gives the content the same available width, whatever the MaxWidth of the Border is. So the
        // content is only measured again when the Border invalidates it.
        auto rootPanel = AddHorizontallyScrollableListView(
            L"<Border x:Name='bounded' MaxWidth='200' HorizontalAlignment='Left'>"
            L"    <Grid>"
            L"        <Grid.ColumnDefinitions>"
            L"            <ColumnDefinition Width='100' />"
            L"        </Grid.ColumnDefinitions>"
            L"        <Rectangle x:Name='content' Width='500' Height='40' />"
            L"    </Grid>"
            L"</Border>");

        // The MaxWidth is smaller than the viewport, so it limits the content.
        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"MaxWidth=200: content DesiredSize.Width=%f", content->DesiredSize.Width);
            VERIFY_ARE_EQUAL(content->DesiredSize.Width, 100.0f);

            bounded->MaxWidth = 1000;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The MaxWidth is now larger than the viewport, so the content can go beyond its available width again.
        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"MaxWidth=1000: content DesiredSize.Width=%f", content->DesiredSize.Width);
            VERIFY_ARE_EQUAL(content->DesiredSize.Width, 500.0f);

            bounded->MaxWidth = 200;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"MaxWidth=200 again: content DesiredSize.Width=%f", content->DesiredSize.Width);
            VERIFY_ARE_EQUAL(content->DesiredSize.Width, 100.0f);
        });
    }

    void ItemsStackPanelIntegrationTests::ContentOfItemIsMeasuredWithinWidthOfItemsStackPanel()
    {
        TestCleanupWrapper cleanup;

        // The item container between the ItemsStackPanel and the content is a non-clipping subtree itself. It must
        // not end the width bound of the panel for the content.
        auto rootPanel = AddListView(
            L"ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Visible'",
            L"<ListView.ItemsPanel>"
            L"    <ItemsPanelTemplate>"
            L"        <ItemsStackPanel Width='200' HorizontalAlignment='Left' />"
            L"    </ItemsPanelTemplate>"
            L"</ListView.ItemsPanel>",
            L"<TextBlock x:Name='content' Text='This text is much wider than the panel that the item is in, so that it needs a lot more than two hundred pixels' />");

        RunOnUIThread([&]()
        {
            auto listView = safe_cast<xaml_controls::ListView^>(rootPanel->FindName(L"listView"));
            auto panel = safe_cast<FrameworkElement^>(listView->ItemsPanelRoot);
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"panel ActualWidth=%f, content DesiredSize.Width=%f", panel->ActualWidth, content->DesiredSize.Width);

            VERIFY_ARE_EQUAL(panel->ActualWidth, 200.0);
            VERIFY_IS_GREATER_THAN(content->DesiredSize.Width, 0.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(content->DesiredSize.Width, 200.0f);
        });
    }

    void ItemsStackPanelIntegrationTests::ContentOfFixedWidthElementKeepsItsHeightInHorizontalList()
    {
        TestCleanupWrapper cleanup;

        // The Width of the Border only bounds the width of its content. The content is taller than the viewport and
        // must keep its height, like it does without the Width.
        auto rootPanel = AddListView(
            L"ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto'"
            L" ScrollViewer.VerticalScrollMode='Enabled' ScrollViewer.VerticalScrollBarVisibility='Visible'",
            L"<ListView.ItemsPanel>"
            L"    <ItemsPanelTemplate>"
            L"        <ItemsStackPanel Orientation='Horizontal' />"
            L"    </ItemsPanelTemplate>"
            L"</ListView.ItemsPanel>",
            L"<Border x:Name='bounded' Width='100' VerticalAlignment='Top'>"
            L"    <Rectangle x:Name='content' Width='50' Height='1000' />"
            L"</Border>");
        auto scrollViewer = GetScrollViewer(rootPanel);

        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"bounded DesiredSize.Height=%f, content DesiredSize.Height=%f, ViewportHeight=%f, ExtentHeight=%f, ScrollableHeight=%f",
                bounded->DesiredSize.Height, content->DesiredSize.Height, scrollViewer->ViewportHeight, scrollViewer->ExtentHeight, scrollViewer->ScrollableHeight);

            VERIFY_ARE_EQUAL(content->DesiredSize.Height, 1000.0f);
            VERIFY_ARE_EQUAL(bounded->DesiredSize.Height, 1000.0f);
        });
    }

    void ItemsStackPanelIntegrationTests::ContentOfMaxWidthElementIsMeasuredWithinItsMaxWidth()
    {
        TestCleanupWrapper cleanup;

        auto rootPanel = AddHorizontallyScrollableListView(
            L"<Border x:Name='bounded' MaxWidth='60' HorizontalAlignment='Left'>"
            L"    <TextBlock x:Name='content' Text='This text is much wider than the border it is in' />"
            L"</Border>");

        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"bounded ActualWidth=%f, content DesiredSize.Width=%f", bounded->ActualWidth, content->DesiredSize.Width);

            VERIFY_ARE_EQUAL(bounded->ActualWidth, 60.0);
            VERIFY_IS_GREATER_THAN(content->DesiredSize.Width, 0.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(content->DesiredSize.Width, 60.0f);
        });
    }

    void ItemsStackPanelIntegrationTests::FixedWidthElementWiderThanViewportScrollsHorizontally()
    {
        TestCleanupWrapper cleanup;

        auto rootPanel = AddHorizontallyScrollableListView(
            L"<Border x:Name='bounded' Width='1000' Height='40' />");
        auto scrollViewer = GetScrollViewer(rootPanel);

        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));

            LOG_OUTPUT(L"bounded DesiredSize.Width=%f, ExtentWidth=%f, ScrollableWidth=%f",
                bounded->DesiredSize.Width, scrollViewer->ExtentWidth, scrollViewer->ScrollableWidth);

            // The element is wider than the viewport, and must not be limited to it.
            VERIFY_ARE_EQUAL(bounded->DesiredSize.Width, 1000.0f);
            VERIFY_ARE_EQUAL(bounded->ActualWidth, 1000.0);

            VERIFY_IS_GREATER_THAN_OR_EQUAL(scrollViewer->ExtentWidth, 1000.0);
            VERIFY_IS_GREATER_THAN(scrollViewer->ScrollableWidth, 0.0);
        });
    }

    void ItemsStackPanelIntegrationTests::ContentWiderThanViewportScrollsHorizontallyWithLargerMaxWidth()
    {
        TestCleanupWrapper cleanup;

        // The MaxWidth is larger than both the viewport and the content, so it is not what limits the content.
        auto rootPanel = AddHorizontallyScrollableListView(
            L"<Border x:Name='bounded' MaxWidth='1000' HorizontalAlignment='Left'>"
            L"    <Rectangle x:Name='content' Width='800' Height='40' />"
            L"</Border>");
        auto scrollViewer = GetScrollViewer(rootPanel);

        RunOnUIThread([&]()
        {
            auto bounded = safe_cast<FrameworkElement^>(rootPanel->FindName(L"bounded"));
            auto content = safe_cast<FrameworkElement^>(rootPanel->FindName(L"content"));

            LOG_OUTPUT(L"bounded DesiredSize.Width=%f, content DesiredSize.Width=%f, ExtentWidth=%f, ScrollableWidth=%f",
                bounded->DesiredSize.Width, content->DesiredSize.Width, scrollViewer->ExtentWidth, scrollViewer->ScrollableWidth);

            VERIFY_ARE_EQUAL(content->DesiredSize.Width, 800.0f);
            VERIFY_ARE_EQUAL(bounded->DesiredSize.Width, 800.0f);

            VERIFY_IS_GREATER_THAN_OR_EQUAL(scrollViewer->ExtentWidth, 800.0);
            VERIFY_IS_GREATER_THAN(scrollViewer->ScrollableWidth, 0.0);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ItemsStackPanel
