// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VariableSizedWrapGridOccupancyIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <ItemsPanelTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Controls::ItemsPanelTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace VariableSizedWrapGrid {

    namespace
    {
        // Verifies the arranged bounds of a stretching child relative to its panel.
        void VerifyArrangedBounds(xaml::FrameworkElement^ child, xaml::UIElement^ panel, float x, float y, float width, float height, int index)
        {
            const auto origin = child->TransformToVisual(panel)->TransformPoint(wf::Point(0.0f, 0.0f));
            LOG_OUTPUT(L"child %d at (%f, %f) size %f x %f", index, origin.X, origin.Y, child->ActualWidth, child->ActualHeight);
            const double scale = LayoutScaleOf(panel);
            VerifyLayoutValue(x, origin.X, scale);
            VerifyLayoutValue(y, origin.Y, scale);
            VerifyLayoutValue(width, child->ActualWidth, scale);
            VerifyLayoutValue(height, child->ActualHeight, scale);
        }
    }

    bool VariableSizedWrapGridOccupancyIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VariableSizedWrapGridOccupancyIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VariableSizedWrapGridOccupancyIntegrationTests::GridViewArrowHomeEndInVerticalOccupancyMap()
    {
        TestCleanupWrapper cleanup;

        // Columns {0,1,2} {3,4,5} {6,7,8} {9}: the last item is alone at the top of the last column.
        const int itemCount = 10;
        const float itemWidth = 70.0f;
        const float itemHeight = 50.0f;
        xaml_controls::GridView^ gridView = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <GridView x:Name='gridView' Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"    <GridView.ItemsPanel>"
                L"      <ItemsPanelTemplate>"
                L"        <VariableSizedWrapGrid Orientation='Vertical' MaximumRowsOrColumns='3' ItemWidth='70' ItemHeight='50'/>"
                L"      </ItemsPanelTemplate>"
                L"    </GridView.ItemsPanel>"
                L"  </GridView>"
                L"</Grid>"));
            gridView = safe_cast<xaml_controls::GridView^>(root->FindName(L"gridView"));
            for (int i = 0; i < itemCount; ++i)
            {
                gridView->Items->Append(i);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Precondition: the vertical occupancy map lays the items out column by column, three per column.
        bool layoutAsExpected = true;
        RunOnUIThread([&]()
        {
            auto panel = gridView->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::VariableSizedWrapGrid^>(panel));
            for (int i = 0; i < itemCount; ++i)
            {
                auto container = dynamic_cast<xaml::FrameworkElement^>(gridView->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(container);
                if (!container) { layoutAsExpected = false; return; }
                const auto origin = container->TransformToVisual(panel)->TransformPoint(wf::Point(0.0f, 0.0f));
                VerifyLayoutValue(itemWidth * (i / 3), origin.X, LayoutScaleOf(panel));
                VerifyLayoutValue(itemHeight * (i % 3), origin.Y, LayoutScaleOf(panel));
            }
        });
        if (!layoutAsExpected) return;

        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        auto focusedIndex = [&]()
        {
            int index = -1;
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(gridView->XamlRoot));
                index = focused ? gridView->IndexFromContainer(focused) : -1;
            });
            return index;
        };

        // Gives the item at startIndex keyboard focus, presses the key and returns the focused item's index.
        auto pressFrom = [&](int startIndex, void (*pressKey)())
        {
            xaml_controls::GridViewItem^ container = nullptr;
            bool hasFocus = false;
            RunOnUIThread([&]()
            {
                container = dynamic_cast<xaml_controls::GridViewItem^>(gridView->ContainerFromIndex(startIndex));
                hasFocus = container && container->FocusState != xaml::FocusState::Unfocused;
            });
            VERIFY_IS_NOT_NULL(container);
            if (!container) return -1;
            // EnsureFocus waits for GotFocus, which never comes when the item already has focus.
            if (!hasFocus)
            {
                FocusTestHelper::EnsureFocus(container, xaml::FocusState::Keyboard);
                TestServices::WindowHelper->WaitForIdle();
            }
            VERIFY_ARE_EQUAL(startIndex, focusedIndex());
            pressKey();
            TestServices::WindowHelper->WaitForIdle();
            return focusedIndex();
        };

        struct KeyProbe
        {
            const wchar_t* name;
            int startIndex;
            void (*pressKey)();
            int expectedIndex;
        };
        const KeyProbe probes[] =
        {
            // Item 4 sits in the middle of the second column.
            { L"Left", 4, []() { TestServices::KeyboardHelper->Left(); }, 1 },
            { L"Right", 4, []() { TestServices::KeyboardHelper->Right(); }, 7 },
            { L"Up", 4, []() { TestServices::KeyboardHelper->Up(); }, 3 },
            { L"Down", 4, []() { TestServices::KeyboardHelper->Down(); }, 5 },
            { L"Home", 4, []() { TestServices::KeyboardHelper->Home(); }, 0 },
            // The last item (9) is in the top row of the last column, not in the last cell of the map.
            { L"End", 4, []() { TestServices::KeyboardHelper->End(); }, itemCount - 1 },
            // Item 5 is in the bottom row: there is no item below it, so focus stays.
            { L"Down from the bottom row", 5, []() { TestServices::KeyboardHelper->Down(); }, 5 },
        };
        for (const auto& probe : probes)
        {
            const int actualIndex = pressFrom(probe.startIndex, probe.pressKey);
            LOG_OUTPUT(L"%s from %d -> focused item %d (expected %d)", probe.name, probe.startIndex, actualIndex, probe.expectedIndex);
            VERIFY_ARE_EQUAL(probe.expectedIndex, actualIndex);
            if (actualIndex != probe.expectedIndex) return;
        }
    }

    void VariableSizedWrapGridOccupancyIntegrationTests::OccupancyMapGrowsBlocksAndClampsSpans()
    {
        TestCleanupWrapper cleanup;

        // More lines than one occupancy block holds (blocks are allocated in chunks of lines).
        const int longItemCount = 110;
        xaml_controls::VariableSizedWrapGrid^ longGrid = nullptr;
        xaml_controls::VariableSizedWrapGrid^ spanGrid = nullptr;
        xaml_controls::VariableSizedWrapGrid^ fixedGrid = nullptr;
        xaml_controls::ScrollViewer^ scroller = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    Orientation='Horizontal' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ScrollViewer x:Name='scroller' Width='60' Height='200' VerticalAlignment='Top'>"
                L"    <VariableSizedWrapGrid x:Name='longGrid' Orientation='Horizontal' MaximumRowsOrColumns='1' ItemWidth='20' ItemHeight='10' HorizontalAlignment='Left'/>"
                L"  </ScrollViewer>"
                L"  <VariableSizedWrapGrid x:Name='spanGrid' Orientation='Horizontal' MaximumRowsOrColumns='2' ItemWidth='50' ItemHeight='30' VerticalAlignment='Top'>"
                L"    <Border Background='Red'/>"
                L"    <Border Background='Green' VariableSizedWrapGrid.ColumnSpan='3'/>"
                L"    <Border Background='Blue'/>"
                L"  </VariableSizedWrapGrid>"
                L"  <VariableSizedWrapGrid x:Name='fixedGrid' Orientation='Horizontal' Width='80' Height='100' ItemWidth='40' ItemHeight='50' VerticalAlignment='Top'>"
                L"    <Border Background='Red' VariableSizedWrapGrid.RowSpan='3'/>"
                L"    <Border Background='Green'/>"
                L"    <Border Background='Blue' VariableSizedWrapGrid.RowSpan='2'/>"
                L"  </VariableSizedWrapGrid>"
                L"</StackPanel>"));
            scroller = safe_cast<xaml_controls::ScrollViewer^>(root->FindName(L"scroller"));
            longGrid = safe_cast<xaml_controls::VariableSizedWrapGrid^>(root->FindName(L"longGrid"));
            spanGrid = safe_cast<xaml_controls::VariableSizedWrapGrid^>(root->FindName(L"spanGrid"));
            fixedGrid = safe_cast<xaml_controls::VariableSizedWrapGrid^>(root->FindName(L"fixedGrid"));
            for (int i = 0; i < longItemCount; ++i)
            {
                longGrid->Children->Append(ref new xaml_controls::Border());
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // One item per line (20 x 10 cells): item i on line i, including the lines past the first block.
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(longItemCount), longGrid->Children->Size);
            for (int i = 0; i < longItemCount; ++i)
            {
                VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(longGrid->Children->GetAt(i)), longGrid, 0.0f, 10.0f * i, 20.0f, 10.0f, i);
            }
            VerifyLayoutValue(20.0, longGrid->DesiredSize.Width, LayoutScaleOf(longGrid));
            VerifyLayoutValue(10.0 * longItemCount, longGrid->DesiredSize.Height, LayoutScaleOf(longGrid));
            VerifyLayoutValue(10.0 * longItemCount, scroller->ExtentHeight, LayoutScaleOf(longGrid));

            // Two items per line: the ColumnSpan=3 item is clamped to the two cells of its own line, so it
            // starts a new line instead of sharing the first one.
            VERIFY_ARE_EQUAL(3u, spanGrid->Children->Size);
            VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(spanGrid->Children->GetAt(0)), spanGrid, 0.0f, 0.0f, 50.0f, 30.0f, 0);
            VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(spanGrid->Children->GetAt(1)), spanGrid, 0.0f, 30.0f, 100.0f, 30.0f, 1);
            VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(spanGrid->Children->GetAt(2)), spanGrid, 0.0f, 60.0f, 50.0f, 30.0f, 2);

            // 80 x 100 panel with 40 x 50 cells: 2 items per line, 2 lines. RowSpan=3 is clamped to both lines;
            // the RowSpan=2 item lands on the last line and is clamped to it.
            VERIFY_ARE_EQUAL(3u, fixedGrid->Children->Size);
            VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(fixedGrid->Children->GetAt(0)), fixedGrid, 0.0f, 0.0f, 40.0f, 100.0f, 0);
            VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(fixedGrid->Children->GetAt(1)), fixedGrid, 40.0f, 0.0f, 40.0f, 50.0f, 1);
            VerifyArrangedBounds(safe_cast<xaml::FrameworkElement^>(fixedGrid->Children->GetAt(2)), fixedGrid, 40.0f, 50.0f, 40.0f, 50.0f, 2);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::VariableSizedWrapGrid
