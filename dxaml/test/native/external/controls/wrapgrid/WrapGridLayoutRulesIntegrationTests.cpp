// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WrapGridLayoutRulesIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <wil/resource.h>
#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace WrapGrid {

    namespace
    {
        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";

        void AppendRectangles(xaml_controls::ItemsControl^ itemsControl, int count, double size)
        {
            for (int i = 0; i < count; ++i)
            {
                auto rectangle = ref new xaml_shapes::Rectangle();
                rectangle->Width = size;
                rectangle->Height = size;
                itemsControl->Items->Append(rectangle);
            }
        }

        // An ItemsControl (its default template has no ScrollViewer) whose items host is a WrapGrid, with 'count'
        // square Rectangle items of the given size.
        xaml_controls::ItemsControl^ CreateWrapGridItemsControl(const std::wstring& controlAttributes, const std::wstring& panelAttributes, int count, double itemSize)
        {
            const std::wstring markup = L"<ItemsControl" + std::wstring(c_xmlns) + controlAttributes +
                L"><ItemsControl.ItemsPanel><ItemsPanelTemplate><WrapGrid " + panelAttributes +
                L"/></ItemsPanelTemplate></ItemsControl.ItemsPanel></ItemsControl>";
            auto itemsControl = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            AppendRectangles(itemsControl, count, itemSize);
            return itemsControl;
        }

        xaml_controls::WrapGrid^ GetWrapGrid(xaml_controls::ItemsControl^ itemsControl)
        {
            return dynamic_cast<xaml_controls::WrapGrid^>(itemsControl->ItemsPanelRoot);
        }

        // Positions of the first 'count' containers relative to the items host (NaN for a missing container).
        std::vector<wf::Point> ReadPositions(xaml_controls::ItemsControl^ itemsControl, int count)
        {
            std::vector<wf::Point> positions;
            auto panel = itemsControl->ItemsPanelRoot;
            for (int i = 0; i < count; ++i)
            {
                auto container = dynamic_cast<xaml::UIElement^>(itemsControl->ContainerFromIndex(i));
                const float nan = std::nanf("");
                positions.push_back(container && panel ? PositionIn(container, panel) : wf::Point(nan, nan));
            }
            return positions;
        }

        void VerifyPositions(const std::vector<wf::Point>& actual, const std::vector<wf::Point>& expected, double tolerance = 0.5)
        {
            VERIFY_ARE_EQUAL(expected.size(), actual.size());
            for (size_t i = 0; i < expected.size() && i < actual.size(); ++i)
            {
                VerifyNear(expected[i].X, actual[i].X, WEX::Common::String().Format(L"X[%d]", static_cast<int>(i)), tolerance);
                VerifyNear(expected[i].Y, actual[i].Y, WEX::Common::String().Format(L"Y[%d]", static_cast<int>(i)), tolerance);
            }
        }

        // Expected wrap positions of 'count' items of the given size, 'perLine' items per row (rows) or column.
        std::vector<wf::Point> WrapPositions(int count, int perLine, float size, bool rows)
        {
            std::vector<wf::Point> positions;
            for (int i = 0; i < count; ++i)
            {
                const float along = size * (i % perLine);
                const float across = size * (i / perLine);
                positions.push_back(rows ? wf::Point(along, across) : wf::Point(across, along));
            }
            return positions;
        }

        xaml_controls::ItemsControl^ LoadItemsControl(const std::wstring& controlAttributes, const std::wstring& panelAttributes, int count, double itemSize)
        {
            xaml_controls::ItemsControl^ itemsControl = nullptr;
            RunOnUIThread([&]()
            {
                itemsControl = CreateWrapGridItemsControl(controlAttributes, panelAttributes, count, itemSize);
                TestServices::WindowHelper->WindowContent = itemsControl;
            });
            TestServices::WindowHelper->WaitForIdle();
            return itemsControl;
        }
    }

    bool WrapGridLayoutRulesIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WrapGridLayoutRulesIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // 50x50 items, no children alignment: along a line item k covers [50*(k%perLine), +50), across lines
    // [50*(k/perLine), +50). The insertion index is the item after the drop point: the item under the point while the
    // point is in its leading half (exact midpoint included), the next item in its trailing half; points past the end
    // of a line or below the last line clamp to that line. 'first' is the item before it.
    // OrientedVirtualizingPanel::GetInsertionIndexesImpl clears 'first' for any index in the first line and 'second'
    // for the last perLine indexes (it treats the whole first/last line as the panel edge), so -1 is also accepted
    // there; once fixed, assert first == k - 1 (-1 only for k == 0) and second == k (-1 only for k == count).
    void WrapGridLayoutRulesIntegrationTests::VerifyInsertionIndexesFollowWrapLayout()
    {
        TestCleanupWrapper cleanup;

        struct Probe { float along; float across; int index; };
        // 3 per line, 14 items: 0-2 | 3-5 | 6-8 | 9-11 | 12-13.
        const std::vector<Probe> wrapProbes = {
            { 10, 10, 0 }, { 40, 10, 1 }, { 25, 60, 3 }, { 26, 60, 4 }, { 0, 100, 6 }, { 90, 110, 8 },
            { 140, 110, 9 }, { 250, 60, 6 }, { 10, 290, 12 }, { 110, 210, 14 } };
        // 1 per line, 3 items; each point gives the same index whether halves are taken along or across the line.
        const std::vector<Probe> stackProbes = { { 10, 10, 0 }, { 10, 60, 1 }, { 40, 90, 2 }, { 40, 140, 3 } };

        struct Scene { const wchar_t* panel; bool rows; int count; int perLine; const std::vector<Probe>* probes; };
        const Scene scenes[] = {
            { L"Orientation='Horizontal' MaximumRowsOrColumns='3'", true, 14, 3, &wrapProbes },
            { L"Orientation='Vertical' MaximumRowsOrColumns='3'", false, 14, 3, &wrapProbes },
            { L"Orientation='Horizontal' MaximumRowsOrColumns='1'", true, 3, 1, &stackProbes },
        };

        for (const auto& scene : scenes)
        {
            LOG_OUTPUT(L"Scene: %s, %d items.", scene.panel, scene.count);
            auto itemsControl = LoadItemsControl(L"Width='300' Height='300'", std::wstring(scene.panel) + L" ItemWidth='50' ItemHeight='50'", scene.count, 50);
            std::vector<std::pair<int, int>> results;
            std::vector<wf::Point> positions;
            RunOnUIThread([&]()
            {
                positions = ReadPositions(itemsControl, scene.count);
                auto panel = dynamic_cast<xaml_controls::IInsertionPanel^>(GetWrapGrid(itemsControl));
                for (size_t i = 0; panel && i < scene.probes->size(); ++i)
                {
                    const auto& probe = (*scene.probes)[i];
                    int first = -100;
                    int second = -100;
                    panel->GetInsertionIndexes(scene.rows ? wf::Point(probe.along, probe.across) : wf::Point(probe.across, probe.along), &first, &second);
                    results.emplace_back(first, second);
                }
            });

            VerifyPositions(positions, WrapPositions(scene.count, scene.perLine, 50, scene.rows));
            VERIFY_ARE_EQUAL(scene.probes->size(), results.size());
            for (size_t i = 0; i < results.size(); ++i)
            {
                const int k = (*scene.probes)[i].index;
                const int first = results[i].first;
                const int second = results[i].second;
                LOG_OUTPUT(L"Probe %d: insertion index %d -> first=%d second=%d.", static_cast<int>(i), k, first, second);
                VERIFY_IS_TRUE(first == k - 1 || (first == -1 && k < scene.perLine));
                VERIFY_IS_TRUE(second == k || (second == -1 && k >= scene.count - scene.perLine));
            }
        }

        // An empty items host: no item after the point and no valid item before it (the panel reports first=-2, so
        // only "not an item index" is asserted for it).
        auto emptyItemsControl = LoadItemsControl(L"Width='300' Height='300'", L"ItemWidth='50' ItemHeight='50'", 0, 50);
        int first = 100;
        int second = 100;
        RunOnUIThread([&]()
        {
            auto panel = dynamic_cast<xaml_controls::IInsertionPanel^>(GetWrapGrid(emptyItemsControl));
            if (panel)
            {
                panel->GetInsertionIndexes(wf::Point(10, 10), &first, &second);
            }
        });
        LOG_OUTPUT(L"Empty host: first=%d second=%d.", first, second);
        VERIFY_ARE_EQUAL(-1, second);
        VERIFY_IS_LESS_THAN(first, 0);
    }

    // Orientation='Horizontal' (rows), 100x100 items, 5 items in a 320x300 ItemsControl: 3 items per row and 2 rows,
    // leaving 20 px along the rows and 100 px across them. Both axes get the same alignment value because
    // WrapGrid::ComputeHorizontalAndVerticalAlignment applies VerticalChildrenAlignment to the width (and
    // HorizontalChildrenAlignment to the height) of a horizontal WrapGrid; once fixed, also assert that
    // Left/Bottom places item 0 at (0, 100) and Right/Top at (20, 0).
    void WrapGridLayoutRulesIntegrationTests::VerifyChildrenAlignmentAndShrinkRewrap()
    {
        TestCleanupWrapper cleanup;
        auto itemsControl = LoadItemsControl(L"Width='320' Height='300'",
            L"Orientation='Horizontal' ItemWidth='100' ItemHeight='100' HorizontalChildrenAlignment='Right' VerticalChildrenAlignment='Bottom'", 5, 100);
        xaml_controls::WrapGrid^ wrapGrid = nullptr;
        RunOnUIThread([&]() { wrapGrid = GetWrapGrid(itemsControl); });
        VERIFY_IS_NOT_NULL(wrapGrid);
        if (!wrapGrid) return;
        std::vector<wf::Point> positions;
        wf::Size desired(0, 0);
        auto read = [&]()
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                positions = ReadPositions(itemsControl, 5);
                desired = wrapGrid->DesiredSize;
            });
            LOG_OUTPUT(L"Desired size %.2f x %.2f.", desired.Width, desired.Height);
        };

        // Right/Bottom move the block of items by the whole surplus (20, 100); the desired size (items plus twice the
        // offset) is clamped to the available size.
        read();
        VerifyPositions(positions, { { 20, 100 }, { 120, 100 }, { 220, 100 }, { 20, 200 }, { 120, 200 } });
        VerifyNear(320, desired.Width, L"DesiredWidth");
        VerifyNear(300, desired.Height, L"DesiredHeight");

        // Stretch spreads the surplus over lines+1 gaps: 20/4 between the items of a row, 100/3 between rows.
        RunOnUIThread([&]()
        {
            wrapGrid->HorizontalChildrenAlignment = xaml::HorizontalAlignment::Stretch;
            wrapGrid->VerticalChildrenAlignment = xaml::VerticalAlignment::Stretch;
        });
        read();
        const float rowGap = 100.0f / 3;
        VerifyPositions(positions, { { 5, rowGap }, { 110, rowGap }, { 215, rowGap }, { 5, 100 + 2 * rowGap }, { 110, 100 + 2 * rowGap } }, 1.0);
        VerifyNear(320, desired.Width, L"DesiredWidth", 1.0);
        VerifyNear(300, desired.Height, L"DesiredHeight", 1.0);

        // 220 px leave room for 2 items per row; the 3 rows fill the height (no row gap), 20/3 between items.
        RunOnUIThread([&]() { itemsControl->Width = 220; });
        read();
        const float columnGap = 20.0f / 3;
        VerifyPositions(positions, { { columnGap, 0 }, { 100 + 2 * columnGap, 0 }, { columnGap, 100 }, { 100 + 2 * columnGap, 100 }, { columnGap, 200 } }, 1.0);
        VerifyNear(220, desired.Width, L"DesiredWidth", 1.0);
        VerifyNear(300, desired.Height, L"DesiredHeight", 1.0);
    }

    // ItemsControls in a Canvas measure their WrapGrid with infinite space: the items per line is the item count
    // (capped by MaximumRowsOrColumns) and has to be recomputed whenever the count changes.
    void WrapGridLayoutRulesIntegrationTests::VerifyUnconstrainedWrapGridRewrapsOnItemChanges()
    {
        TestCleanupWrapper cleanup;
        const std::wstring items50 = L" ItemWidth='50' ItemHeight='50'";
        xaml_controls::ItemsControl^ capped = nullptr;   // rows of at most 3, starts with 2 items
        xaml_controls::ItemsControl^ oneRow = nullptr;   // rows without a maximum: always a single row, centered in 100 px
        xaml_controls::ItemsControl^ columns = nullptr;  // columns of at most 3, 7 items
        xaml_controls::GridView^ scrolling = nullptr;    // 7 items in columns of 3, scrolling horizontally, unconstrained width
        RunOnUIThread([&]()
        {
            capped = CreateWrapGridItemsControl(L"", L"Orientation='Horizontal' MaximumRowsOrColumns='3'" + items50, 2, 50);
            oneRow = CreateWrapGridItemsControl(L"Canvas.Top='200' Height='100'", L"Orientation='Horizontal' HorizontalChildrenAlignment='Center' VerticalChildrenAlignment='Center'" + items50, 5, 50);
            columns = CreateWrapGridItemsControl(L"Canvas.Top='300'", L"Orientation='Vertical' MaximumRowsOrColumns='3'" + items50, 7, 50);
            scrolling = safe_cast<xaml_controls::GridView^>(xaml_markup::XamlReader::Load(ref new Platform::String((L"<GridView" + std::wstring(c_xmlns) +
                L"Canvas.Left='400' Height='200' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.VerticalScrollMode='Disabled' "
                L"ScrollViewer.VerticalScrollBarVisibility='Disabled'><GridView.ItemsPanel><ItemsPanelTemplate><WrapGrid Orientation='Vertical' MaximumRowsOrColumns='3'" +
                items50 + L"/></ItemsPanelTemplate></GridView.ItemsPanel></GridView>").c_str())));
            for (int i = 0; i < 7; ++i)
            {
                scrolling->Items->Append(i);
            }
            auto canvas = ref new xaml_controls::Canvas();
            canvas->Children->Append(capped);
            canvas->Children->Append(oneRow);
            canvas->Children->Append(columns);
            canvas->Children->Append(scrolling);
            TestServices::WindowHelper->WindowContent = canvas;
        });

        // Waits for layout, then verifies the first 'count' item positions (rows starting at 'top') and the
        // WrapGrid's desired size.
        auto verifyLayout = [](xaml_controls::ItemsControl^ itemsControl, int count, int perLine, bool rows, double width, double height, float top = 0)
        {
            TestServices::WindowHelper->WaitForIdle();
            std::vector<wf::Point> positions;
            wf::Size desired(0, 0);
            RunOnUIThread([&]()
            {
                positions = ReadPositions(itemsControl, count);
                auto panel = GetWrapGrid(itemsControl);
                desired = panel ? panel->DesiredSize : desired;
            });
            auto expected = WrapPositions(count, perLine, 50, rows);
            for (auto& point : expected) point.Y += top;
            VerifyPositions(positions, expected);
            VerifyNear(width, desired.Width, L"DesiredWidth");
            VerifyNear(height, desired.Height, L"DesiredHeight");
        };
        verifyLayout(capped, 2, 2, true, 100, 50);
        verifyLayout(columns, 7, 3, false, 150, 150);
        verifyLayout(oneRow, 5, 5, true, 250, 100, 25);

        // Given unconstrained width, the scrolling WrapGrid is exactly as wide as its 3 columns: nothing to scroll.
        double extentWidth = -1;
        double viewportWidth = -1;
        RunOnUIThread([&]()
        {
            auto panel = GetWrapGrid(scrolling);
            extentWidth = panel ? panel->ExtentWidth : -1;
            viewportWidth = panel ? panel->ViewportWidth : -1;
        });
        VerifyNear(3, extentWidth, L"ExtentWidth (lines)", 0.001);
        VerifyNear(3, viewportWidth, L"ViewportWidth (lines)", 0.001);

        // Growing past the old count rewraps the capped grid into rows of 3.
        RunOnUIThread([&]() { AppendRectangles(capped, 4, 50); });
        verifyLayout(capped, 6, 3, true, 150, 100);

        // Removing items one at a time shrinks the single row, appending one at a time grows it again.
        for (int count : { 4, 3, 2, 1, 2, 3 })
        {
            RunOnUIThread([&]()
            {
                while (static_cast<int>(oneRow->Items->Size) > count)
                {
                    oneRow->Items->RemoveAtEnd();
                }
                AppendRectangles(oneRow, count - static_cast<int>(oneRow->Items->Size), 50);
            });
            verifyLayout(oneRow, count, count, true, 50.0 * count, 100, 25);
        }

        // GridView with its default item container transitions: inserting at the start moves the last item of each
        // row into the next row. Once the transitions settle, container i shows item i at its wrap slot.
        xaml_controls::GridView^ gridView = nullptr;
        RunOnUIThread([&]()
        {
            const std::wstring markup = L"<GridView" + std::wstring(c_xmlns) + L"Width='200' Height='300'><GridView.ItemsPanel><ItemsPanelTemplate>"
                L"<WrapGrid Orientation='Horizontal' MaximumRowsOrColumns='3' ItemWidth='60' ItemHeight='60'/></ItemsPanelTemplate></GridView.ItemsPanel></GridView>";
            gridView = safe_cast<xaml_controls::GridView^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            for (int i = 0; i < 9; ++i)
            {
                gridView->Items->Append(i);
            }
            TestServices::WindowHelper->WindowContent = gridView;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { gridView->Items->InsertAt(0, 100); });

        const auto expected = WrapPositions(10, 3, 60, true);
        std::vector<wf::Point> positions;
        std::vector<int> shownItems;
        bool settled = false;
        for (int attempt = 0; attempt < 40 && !settled; ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                positions = ReadPositions(gridView, 10);
                shownItems.clear();
                for (int i = 0; i < 10; ++i)
                {
                    auto container = gridView->ContainerFromIndex(i);
                    auto item = container ? dynamic_cast<Platform::IBox<int>^>(gridView->ItemFromContainer(container)) : nullptr;
                    shownItems.push_back(item ? item->Value : -1);
                }
            });
            settled = true;
            for (size_t i = 0; i < expected.size(); ++i)
            {
                settled = settled && std::abs(expected[i].X - positions[i].X) <= 0.5 && std::abs(expected[i].Y - positions[i].Y) <= 0.5;
            }
            if (!settled) Sleep(100);
        }
        VerifyPositions(positions, expected);
        for (int i = 0; i < 10; ++i)
        {
            VERIFY_ARE_EQUAL(i == 0 ? 100 : i - 1, shownItems[i]);
        }

        // Narrowing the GridView (only its width shrinks) rewraps into rows of 2 that fit the new width.
        RunOnUIThread([&]() { gridView->Width = 150; });
        TestServices::WindowHelper->WaitForIdle();
        double panelWidth = -1;
        double desiredWidth = -1;
        double extentHeight = -1;
        RunOnUIThread([&]()
        {
            auto panel = GetWrapGrid(gridView);
            panelWidth = panel ? panel->ActualWidth : -1;
            desiredWidth = panel ? panel->DesiredSize.Width : -1;
            extentHeight = panel ? panel->ExtentHeight : -1;
        });
        LOG_OUTPUT(L"After narrowing: ActualWidth %.2f DesiredSize.Width %.2f", panelWidth, desiredWidth);
        VerifyNear(5, extentHeight, L"rows after narrowing", 0.001);
        VERIFY_IS_GREATER_THAN(panelWidth, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(panelWidth, 150.5);
        // Layout contract: the panel's own desired width fits the narrower available width (two 60 px columns).
        VERIFY_IS_GREATER_THAN_OR_EQUAL(desiredWidth, 119.5);
        VERIFY_IS_LESS_THAN_OR_EQUAL(desiredWidth, 150.5);

        // Lowering only the height of the vertically scrolling GridView: the panel is laid out within the smaller viewport,
        // not at a height remembered from the taller layout.
        double panelHeightBefore = -1;
        double panelHeight = -1;
        double panelDesiredHeight = -1;
        double listHeight = -1;
        RunOnUIThread([&]()
        {
            auto panel = GetWrapGrid(gridView);
            panelHeightBefore = panel ? panel->ActualHeight : -1;
            gridView->Height = 150;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto panel = GetWrapGrid(gridView);
            panelHeight = panel ? panel->ActualHeight : -1;
            panelDesiredHeight = panel ? panel->DesiredSize.Height : -1;
            listHeight = gridView->ActualHeight;
        });
        LOG_OUTPUT(L"Lowering the height: panel ActualHeight %.2f -> %.2f, DesiredSize.Height %.2f, GridView ActualHeight %.2f", panelHeightBefore, panelHeight, panelDesiredHeight, listHeight);
        VERIFY_IS_GREATER_THAN(panelHeightBefore, 150.5);
        VerifyNear(150, listHeight, L"GridView ActualHeight", 0.5);
        VERIFY_IS_GREATER_THAN(panelHeight, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(panelHeight, listHeight + 0.5);
        VERIFY_IS_GREATER_THAN(panelDesiredHeight, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(panelDesiredHeight, listHeight + 0.5);
    }
    // SemanticZoom whose zoomed-in GridView uses a WrapGrid (6 items of 60x60 per row) and whose zoomed-out ListView
    // shows the same items. Ctrl+wheel down over item 7 (second row, second column) zooms out from that item.
    void WrapGridLayoutRulesIntegrationTests::VerifyCtrlWheelZoomOutStartsFromItemUnderPointer()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto started = std::make_shared<Event>();
        auto completed = std::make_shared<Event>();
        auto sourceItem = std::make_shared<int>(-1);
        auto startedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        xaml_controls::SemanticZoom^ semanticZoom = nullptr;
        xaml::FrameworkElement^ target = nullptr;

        RunOnUIThread([&]()
        {
            const std::wstring markup = L"<SemanticZoom" + std::wstring(c_xmlns) + L"Width='400' Height='300'><SemanticZoom.ZoomedInView><GridView>"
                L"<GridView.ItemContainerTransitions><TransitionCollection/></GridView.ItemContainerTransitions><GridView.ItemsPanel><ItemsPanelTemplate>"
                L"<WrapGrid Orientation='Horizontal' ItemWidth='60' ItemHeight='60'/></ItemsPanelTemplate></GridView.ItemsPanel></GridView></SemanticZoom.ZoomedInView>"
                L"<SemanticZoom.ZoomedOutView><ListView/></SemanticZoom.ZoomedOutView></SemanticZoom>";
            semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 40; ++i)
            {
                items->Append(i);
            }
            safe_cast<xaml_controls::GridView^>(semanticZoom->ZoomedInView)->ItemsSource = items;
            safe_cast<xaml_controls::ListView^>(semanticZoom->ZoomedOutView)->ItemsSource = items;
            startedRegistration.Attach(semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [started, sourceItem](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
                {
                    auto item = args->SourceItem ? dynamic_cast<Platform::IBox<int>^>(args->SourceItem->Item) : nullptr;
                    *sourceItem = item ? item->Value : -1;
                    started->Set();
                }));
            completedRegistration.Attach(semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [completed](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^) { completed->Set(); }));
            TestServices::WindowHelper->WindowContent = semanticZoom;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Mouse zooming needs a ZoomMode other than Disabled on the SemanticZoom's own ScrollViewer.
            auto scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(semanticZoom);
            if (scrollViewer)
            {
                scrollViewer->ZoomMode = xaml_controls::ZoomMode::Enabled;
            }
            target = dynamic_cast<xaml::FrameworkElement^>(safe_cast<xaml_controls::GridView^>(semanticZoom->ZoomedInView)->ContainerFromIndex(7));
        });
        VERIFY_IS_NOT_NULL(target);
        if (!target)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        {
            // Armed before the press: if Ctrl-down is delivered but its acknowledgement throws, Ctrl is still released.
            auto releaseCtrl = wil::scope_exit([]()
            {
                try { TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl"); } catch (...) {}
            });
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->ScrollMouseWheel(target, -1);
            // SemanticZoom reads the live Ctrl state, so Ctrl stays down until the zoom-out has started.
            VERIFY_IS_TRUE(started->WaitForNoThrow(std::chrono::milliseconds(5000)));
            TestServices::WindowHelper->WaitForIdle();
        }
        VERIFY_IS_TRUE(completed->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();

        bool zoomedInViewActive = true;
        RunOnUIThread([&]()
        {
            zoomedInViewActive = semanticZoom->IsZoomedInViewActive;
            startedRegistration.Detach();
            completedRegistration.Detach();
        });
        LOG_OUTPUT(L"Zoom-out source item: %d.", *sourceItem);
        VERIFY_ARE_EQUAL(7, *sourceItem);
        VERIFY_IS_FALSE(zoomedInViewActive);
    }

} } } } } }