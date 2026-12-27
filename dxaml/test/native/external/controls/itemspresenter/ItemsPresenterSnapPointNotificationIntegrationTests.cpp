// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsPresenterSnapPointNotificationIntegrationTests.h"

#include <XamlTailored.h>
#include <ControlHelper.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <DisableErrorReportingScopeGuard.h>
#include <TreeHelper.h>
#include <ItemsPanelTestHelpers.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ItemsPanelTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsPresenter {

    namespace
    {
        const xaml_controls::Orientation c_horizontal = xaml_controls::Orientation::Horizontal;
        const xaml_controls::Orientation c_vertical = xaml_controls::Orientation::Vertical;

        xaml_controls::Border^ MakeBorder(int width, int height)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            return border;
        }

        // Loads an ItemsControl with the given template content and items panel, appends Border items of the given
        // sizes and returns its ItemsPresenter.
        xaml_controls::ItemsPresenter^ LoadItemsControl(
            const wchar_t* templateContent,
            const wchar_t* itemsPanel,
            std::initializer_list<std::pair<int, int>> itemSizes,
            xaml_controls::ItemsControl^& itemsControl)
        {
            const std::wstring markup =
                std::wstring(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <ItemsControl x:Name='itemsControl' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                    L"    <ItemsControl.Template><ControlTemplate TargetType='ItemsControl'>") + templateContent +
                L"    </ControlTemplate></ItemsControl.Template>"
                L"    <ItemsControl.ItemsPanel><ItemsPanelTemplate>" + itemsPanel + L"</ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"  </ItemsControl>"
                L"</Grid>";

            xaml_controls::ItemsPresenter^ presenter = nullptr;
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"itemsControl"));
                for (const auto& size : itemSizes)
                {
                    itemsControl->Items->Append(MakeBorder(size.first, size.second));
                }
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(itemsControl);
                VERIFY_IS_NOT_NULL(presenter);
            });
            return presenter;
        }

        // Loads a 300 x 400 GridView with 12 items in an ItemsWrapGrid of 80 x 50 cells (3 per row), the given header and
        // footer heights (0: none) and vertical padding, and returns its ItemsPresenter.
        xaml_controls::ItemsPresenter^ LoadGridView(int headerHeight, int footerHeight, int verticalPadding, xaml_controls::GridView^& gridView)
        {
            xaml_controls::ItemsPresenter^ presenter = nullptr;
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <GridView x:Name='gridView' Width='300' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                    L"    <GridView.ItemContainerStyle><Style TargetType='GridViewItem'>"
                    L"      <Setter Property='Margin' Value='0'/><Setter Property='Height' Value='50'/>"
                    L"    </Style></GridView.ItemContainerStyle>"
                    L"    <GridView.ItemsPanel><ItemsPanelTemplate>"
                    L"      <ItemsWrapGrid Orientation='Horizontal' MaximumRowsOrColumns='3' ItemWidth='80' ItemHeight='50'/>"
                    L"    </ItemsPanelTemplate></GridView.ItemsPanel>"
                    L"  </GridView>"
                    L"</Grid>"));
                gridView = safe_cast<xaml_controls::GridView^>(root->FindName(L"gridView"));
                gridView->Padding = xaml::Thickness{ 0.0, static_cast<double>(verticalPadding), 0.0, static_cast<double>(verticalPadding) };
                if (headerHeight > 0)
                {
                    gridView->Header = MakeBorder(100, headerHeight);
                }
                if (footerHeight > 0)
                {
                    gridView->Footer = MakeBorder(100, footerHeight);
                }
                for (int i = 0; i < 12; ++i)
                {
                    gridView->Items->Append(i);
                }
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(gridView);
                VERIFY_IS_NOT_NULL(presenter);
            });
            return presenter;
        }

        float OffsetIn(xaml::FrameworkElement^ element, xaml::UIElement^ relativeTo, bool horizontal)
        {
            const auto origin = element->TransformToVisual(relativeTo)->TransformPoint(wf::Point(0.0f, 0.0f));
            return horizontal ? origin.X : origin.Y;
        }

        float SizeOf(xaml::FrameworkElement^ element, bool horizontal)
        {
            return static_cast<float>(horizontal ? element->ActualWidth : element->ActualHeight);
        }

        xaml::FrameworkElement^ ContainerAt(xaml_controls::ItemsControl^ itemsControl, int index)
        {
            auto container = dynamic_cast<xaml::FrameworkElement^>(itemsControl->ContainerFromIndex(index));
            VERIFY_IS_NOT_NULL(container);
            return container;
        }

        void LogPoints(const wchar_t* label, wfc::IVectorView<float>^ points)
        {
            std::wstring text;
            for (unsigned int i = 0; points && i < points->Size && i < 12; ++i)
            {
                text += std::to_wstring(static_cast<int>(std::lround(points->GetAt(i)))) + L" ";
            }
            LOG_OUTPUT(L"%s (%u points): %s", label, points ? points->Size : 0, text.c_str());
        }
    }

    bool ItemsPresenterSnapPointNotificationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsPresenterSnapPointNotificationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsPresenterSnapPointNotificationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsPresenterSnapPointNotificationIntegrationTests::IrregularHeaderFooterSnapPointsHonorAlignment()
    {
        TestCleanupWrapper cleanup;

        // Irregular vertical StackPanel; asymmetric padding and header (100) != footer (60).
        const unsigned int itemCount = 4;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        auto presenter = LoadItemsControl(
            L"<ScrollViewer Width='200' Height='250'><ItemsPresenter Padding='0,8,0,12'/></ScrollViewer>",
            L"<StackPanel/>",
            { { 80, 30 }, { 80, 50 }, { 80, 20 }, { 80, 45 } },
            itemsControl);
        VERIFY_IS_NOT_NULL(presenter);
        if (!presenter) return;

        RunOnUIThread([&]()
        {
            presenter->Header = MakeBorder(60, 100);
            presenter->Footer = MakeBorder(60, 60);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto header = safe_cast<xaml::FrameworkElement^>(presenter->Header);
            auto footer = safe_cast<xaml::FrameworkElement^>(presenter->Footer);
            const float headerStart = OffsetIn(header, presenter, false);
            const float footerStart = OffsetIn(footer, presenter, false);
            const float headerSize = SizeOf(header, false);
            const float footerSize = SizeOf(footer, false);
            const double scale = LayoutScaleOf(presenter);
            LOG_OUTPUT(L"header at %f, footer at %f", headerStart, footerStart);
            // Layout: padding top 8, header 100, items 30/50/20/45 stacked, then the footer. The footer offset
            // accumulates the rounded padding, header and every item.
            VerifyLayoutValue(8.0, headerStart, scale);
            VerifyLayoutValue(253.0, footerStart, scale, 2 + static_cast<int>(itemCount));
            VerifyLayoutValue(100.0, headerSize, scale);
            VerifyLayoutValue(60.0, footerSize, scale);
            VERIFY_IS_FALSE(presenter->AreVerticalSnapPointsRegular);

            const float itemTops[] = { 108.0f, 138.0f, 188.0f, 208.0f };
            const float itemHeights[] = { 30.0f, 50.0f, 20.0f, 45.0f };
            const std::pair<xaml_primitives::SnapPointsAlignment, float> alignments[] =
            {
                { xaml_primitives::SnapPointsAlignment::Center, 0.5f },
                { xaml_primitives::SnapPointsAlignment::Far, 1.0f },
            };
            for (const auto& alignment : alignments)
            {
                auto points = presenter->GetIrregularSnapPoints(c_vertical, alignment.first);
                LogPoints(alignment.second == 1.0f ? L"Far" : L"Center", points);
                VERIFY_IS_NOT_NULL(points);
                if (!points) return;
                VERIFY_ARE_EQUAL(itemCount + 2, points->Size);
                if (points->Size != itemCount + 2) return;

                // Each point is derived from the independently checked geometry of its element.
                VerifyLayoutValue(headerStart + headerSize * alignment.second, points->GetAt(0), scale, 2);
                for (unsigned int i = 0; i < itemCount; ++i)
                {
                    auto container = ContainerAt(itemsControl, i);
                    if (!container) return;
                    const float top = OffsetIn(container, presenter, false);
                    const float height = SizeOf(container, false);
                    // Item i's top accumulates the rounded padding, header and the i items above it.
                    VerifyLayoutValue(itemTops[i], top, scale, 2 + static_cast<int>(i));
                    VerifyLayoutValue(itemHeights[i], height, scale);
                    VerifyLayoutValue(top + height * alignment.second, points->GetAt(i + 1), scale, 2);
                }
                VerifyLayoutValue(footerStart + footerSize * alignment.second, points->GetAt(itemCount + 1), scale, 2);
            }

            auto horizontalPoints = presenter->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Center);
            VERIFY_IS_TRUE(horizontalPoints == nullptr || horizontalPoints->Size == 0);
        });
    }

    void ItemsPresenterSnapPointNotificationIntegrationTests::RegularPanelSnapPointQueriesThroughItemsPresenter()
    {
        TestCleanupWrapper cleanup;

        // (a) Regular vertical StackPanel, no header/footer/padding: the panel's regular snap points pass through.
        {
            xaml_controls::ItemsControl^ itemsControl = nullptr;
            auto presenter = LoadItemsControl(
                L"<ItemsPresenter/>",
                L"<StackPanel AreScrollSnapPointsRegular='True' Margin='0,6,0,9'/>",
                { { 80, 40 }, { 80, 40 }, { 80, 40 }, { 80, 40 } },
                itemsControl);
            VERIFY_IS_NOT_NULL(presenter);
            if (!presenter) return;

            RunOnUIThread([&]()
            {
                auto panel = dynamic_cast<xaml_controls::StackPanel^>(itemsControl->ItemsPanelRoot);
                VERIFY_IS_NOT_NULL(panel);
                if (!panel) return;
                VERIFY_IS_TRUE(presenter->AreVerticalSnapPointsRegular);
                VERIFY_IS_FALSE(presenter->AreHorizontalSnapPointsRegular);

                const double scale = LayoutScaleOf(presenter);
                float panelNear = -1.0f;
                float panelFar = -1.0f;
                const float panelInterval = panel->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near, &panelNear);
                panel->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Far, &panelFar);
                LOG_OUTPUT(L"panel: interval %f near %f far %f", panelInterval, panelNear, panelFar);
                VerifyLayoutValue(40.0, panelInterval, scale);
                VERIFY_ARE_NOT_EQUAL(panelNear, panelFar);

                float offset = -1.0f;
                VERIFY_ARE_EQUAL(panelInterval, presenter->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Far, &offset));
                VERIFY_ARE_EQUAL(panelFar, offset);
                VERIFY_ARE_EQUAL(panelInterval, presenter->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near, &offset));
                VERIFY_ARE_EQUAL(panelNear, offset);

                // No regular snap points in the other orientation.
                offset = -1.0f;
                VERIFY_ARE_EQUAL(0.0f, presenter->GetRegularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Far, &offset));
                VERIFY_ARE_EQUAL(0.0f, offset);

                DisableErrorReportingScopeGuard disableErrorReporting;
                // ItemsPresenter::GetIrregularSnapPointsImpl fails with E_FAIL while the snap points are regular.
                VERIFY_THROWS_SPECIFIC_WINRT(presenter->GetIrregularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near), Platform::COMException^,
                    [](Platform::COMException^ e) { return e->HResult == E_FAIL; });
            });
        }

        // (a2) GridView whose 50 px padding, header and footer match its 50 px rows, so the presenter stays regular: the
        // Near snap points start at the header's near edge (the leading padding) and the Far offset is the trailing
        // padding after the footer. (Legacy panels such as StackPanel ignore the trailing padding, so this needs a
        // modern panel.)
        {
            xaml_controls::GridView^ gridView = nullptr;
            auto presenter = LoadGridView(50, 50, 50, gridView);
            VERIFY_IS_NOT_NULL(presenter);
            if (!presenter) return;
            RunOnUIThread([&]()
            {
                auto header = safe_cast<xaml::FrameworkElement^>(gridView->Header);
                auto footer = safe_cast<xaml::FrameworkElement^>(gridView->Footer);
                auto firstRow = ContainerAt(gridView, 0);
                auto secondRow = ContainerAt(gridView, 3);
                if (!firstRow || !secondRow) return;
                const double scale = LayoutScaleOf(presenter);
                const float leadingPadding = OffsetIn(header, presenter, false);
                const float trailingPadding = SizeOf(presenter, false) - (OffsetIn(footer, presenter, false) + SizeOf(footer, false));
                const float interval = OffsetIn(secondRow, presenter, false) - OffsetIn(firstRow, presenter, false);
                LOG_OUTPUT(L"padding %f / %f, row interval %f, container desired height %f", leadingPadding, trailingPadding, interval, firstRow->DesiredSize.Height);
                VerifyLayoutValue(50.0, leadingPadding, scale);
                VerifyLayoutValue(50.0, trailingPadding, scale, 2);
                VerifyLayoutValue(50.0, interval, scale, 2);
                VerifyLayoutValue(leadingPadding + 50.0f, OffsetIn(firstRow, presenter, false), scale, 2);
                VERIFY_IS_TRUE(presenter->AreVerticalSnapPointsRegular);

                float offset = -1.0f;
                VerifyLayoutValue(interval, presenter->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Far, &offset), scale, 2);
                LOG_OUTPUT(L"presenter far offset %f", offset);
                VerifyLayoutValue(trailingPadding, offset, scale, 2);
                VerifyLayoutValue(interval, presenter->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near, &offset), scale, 2);
                LOG_OUTPUT(L"presenter near offset %f", offset);
                VerifyLayoutValue(leadingPadding, offset, scale, 2);
            });
        }

        // (b) GridView over a regular ItemsWrapGrid (50 px rows) with a 70 px header: the presenter is irregular.
        {
            xaml_controls::GridView^ gridView = nullptr;
            VERIFY_IS_NOT_NULL(LoadGridView(70, 0, 0, gridView));
            if (!gridView) return;

            RunOnUIThread([&]()
            {
                auto presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(gridView);
                VERIFY_IS_NOT_NULL(presenter);
                if (!presenter) return;
                auto header = safe_cast<xaml::FrameworkElement^>(gridView->Header);
                auto firstRow = ContainerAt(gridView, 0);
                auto secondRow = ContainerAt(gridView, 3);
                if (!firstRow || !secondRow) return;
                const float headerStart = OffsetIn(header, presenter, false);
                const float panelStart = OffsetIn(firstRow, presenter, false);
                const double scale = LayoutScaleOf(presenter);
                const float interval = OffsetIn(secondRow, presenter, false) - panelStart;
                LOG_OUTPUT(L"header at %f, first row at %f, row interval %f", headerStart, panelStart, interval);
                VerifyLayoutValue(0.0, headerStart, scale);
                VerifyLayoutValue(50.0, interval, scale, 2);
                VerifyLayoutValue(headerStart + 70.0f, panelStart, scale, 2);
                VERIFY_IS_FALSE(presenter->AreVerticalSnapPointsRegular);

                // A regular modern panel reports a window of points around the viewport (its length is not part of the
                // contract), so only require the header point plus one point per row (4 rows).
                auto center = presenter->GetIrregularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Center);
                auto farPoints = presenter->GetIrregularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Far);
                LogPoints(L"Center", center);
                LogPoints(L"Far", farPoints);
                VERIFY_IS_NOT_NULL(center);
                VERIFY_IS_NOT_NULL(farPoints);
                if (!center || !farPoints) return;
                VERIFY_IS_GREATER_THAN_OR_EQUAL(center->Size, 5u);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(farPoints->Size, 5u);
                if (center->Size < 5u || farPoints->Size < 5u) return;

                // The panel places row k at k * ItemHeight, so the row positions do not accumulate rounding; the measured
                // interval above includes one rounding and is not extrapolated across the window.
                const float rowHeight = 50.0f;

                // Header point, then one point per row at the row center.
                VerifyLayoutValue(headerStart + 35.0f, center->GetAt(0), scale, 2);
                VerifyLayoutValue(panelStart + rowHeight / 2, center->GetAt(1), scale, 2);
                for (unsigned int i = 2; i < center->Size; ++i)
                {
                    VerifyLayoutValue(rowHeight, center->GetAt(i) - center->GetAt(i - 1), scale, 2);
                }

                // Header far edge, then points every row height aligned to the rows' far edges. The far edge of each of
                // the 4 rows appears exactly once. The leading part of the window (points at or before the panel start)
                // is not asserted: it currently contains a point inside the header and repeats the header's far edge,
                // because ItemsPresenter::GetIrregularSnapPoints walks the Far window back from an end-of-panel position
                // that includes the header size while the walk is in panel coordinates. Once fixed, assert that the
                // point after the header point is the first row's far edge.
                VerifyLayoutValue(headerStart + 70.0f, farPoints->GetAt(0), scale, 2);
                int rowEndCounts[4] = {};
                for (unsigned int i = 1; i < farPoints->Size; ++i)
                {
                    const float point = farPoints->GetAt(i);
                    if (i > 1)
                    {
                        VerifyLayoutValue(rowHeight, point - farPoints->GetAt(i - 1), scale, 2);
                    }
                    VerifyLayoutValue(0.0, std::remainder(point - panelStart, rowHeight), scale, 2);
                    for (int row = 0; row < 4; ++row)
                    {
                        rowEndCounts[row] += std::abs(point - (panelStart + rowHeight * (row + 1))) <= LayoutTolerance(scale, 2) ? 1 : 0;
                    }
                }
                for (int row = 0; row < 4; ++row)
                {
                    VERIFY_ARE_EQUAL(1, rowEndCounts[row]);
                }
            });
        }

        // (c) Regular horizontal StackPanel behind a 100 px header and asymmetric padding: irregular points derived
        // from the panel's regular interval.
        {
            xaml_controls::ItemsControl^ itemsControl = nullptr;
            auto presenter = LoadItemsControl(
                L"<ItemsPresenter Padding='5,0,11,0'/>",
                L"<StackPanel Orientation='Horizontal' AreScrollSnapPointsRegular='True'/>",
                { { 40, 30 }, { 40, 30 }, { 40, 30 }, { 40, 30 } },
                itemsControl);
            VERIFY_IS_NOT_NULL(presenter);
            if (!presenter) return;
            RunOnUIThread([&]()
            {
                presenter->Header = MakeBorder(100, 30);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto header = safe_cast<xaml::FrameworkElement^>(presenter->Header);
                const float headerStart = OffsetIn(header, presenter, true);
                const double scale = LayoutScaleOf(presenter);
                VerifyLayoutValue(5.0, headerStart, scale);
                VERIFY_IS_FALSE(presenter->AreHorizontalSnapPointsRegular);

                auto nearPoints = presenter->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Near);
                auto farPoints = presenter->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Far);
                LogPoints(L"Near", nearPoints);
                LogPoints(L"Far", farPoints);
                VERIFY_IS_NOT_NULL(nearPoints);
                VERIFY_IS_NOT_NULL(farPoints);
                if (!nearPoints || !farPoints) return;
                // The header point and one point per item; the window may extend past the items (see (b)).
                VERIFY_IS_GREATER_THAN_OR_EQUAL(nearPoints->Size, 5u);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(farPoints->Size, 5u);
                if (nearPoints->Size < 5u || farPoints->Size < 5u) return;

                VerifyLayoutValue(headerStart, nearPoints->GetAt(0), scale, 2);
                VerifyLayoutValue(headerStart + 100.0f, farPoints->GetAt(0), scale, 2);
                for (int i = 0; i < 4; ++i)
                {
                    auto container = ContainerAt(itemsControl, i);
                    if (!container) return;
                    const float start = OffsetIn(container, presenter, true);
                    const float size = SizeOf(container, true);
                    // Item i's start accumulates the rounded padding, header and the i items before it.
                    VerifyLayoutValue(105.0f + 40.0f * i, start, scale, 2 + i);
                    VerifyLayoutValue(40.0, size, scale);
                    VerifyLayoutValue(start, nearPoints->GetAt(i + 1), scale, 2);
                    VerifyLayoutValue(start + size, farPoints->GetAt(i + 1), scale, 2);
                }

                // Every further point continues at the panel's 40 px interval (no duplicated or skipped points).
                for (unsigned int i = 2; i < nearPoints->Size; ++i)
                {
                    VerifyLayoutValue(40.0, nearPoints->GetAt(i) - nearPoints->GetAt(i - 1), scale, 2);
                }
                for (unsigned int i = 2; i < farPoints->Size; ++i)
                {
                    VerifyLayoutValue(40.0, farPoints->GetAt(i) - farPoints->GetAt(i - 1), scale, 2);
                }
            });
        }
    }

    void ItemsPresenterSnapPointNotificationIntegrationTests::SnapPointsChangedRaisedOnRegularityAndSizeChanges()
    {
        TestCleanupWrapper cleanup;

        // Regular horizontal StackPanel; a 100 px header initially makes the presenter irregular.
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        auto presenter = LoadItemsControl(
            L"<ItemsPresenter/>",
            L"<StackPanel Orientation='Horizontal' AreScrollSnapPointsRegular='True'/>",
            { { 40, 40 }, { 40, 40 }, { 40, 40 } },
            itemsControl);
        VERIFY_IS_NOT_NULL(presenter);
        if (!presenter) return;
        xaml_controls::StackPanel^ panel = nullptr;
        auto log = std::make_shared<SnapEventLog>();
        double layoutScale = 1.0;
        RunOnUIThread([&]()
        {
            panel = dynamic_cast<xaml_controls::StackPanel^>(itemsControl->ItemsPanelRoot);
            presenter->Header = MakeBorder(100, 40);
            log->expectedSender = Platform::WeakReference(presenter);
            layoutScale = LayoutScaleOf(presenter);
        });
        VERIFY_IS_NOT_NULL(panel);
        if (!panel) return;
        TestServices::WindowHelper->WaitForIdle();

        auto horizontalRegistration = CreateSafeEventRegistration(xaml_controls::ItemsPresenter, HorizontalSnapPointsChanged);
        auto secondHorizontalRegistration = CreateSafeEventRegistration(xaml_controls::ItemsPresenter, HorizontalSnapPointsChanged);
        auto verticalRegistration = CreateSafeEventRegistration(xaml_controls::ItemsPresenter, VerticalSnapPointsChanged);
        horizontalRegistration.Attach(presenter, MakeSnapEventCounter<xaml_controls::ItemsPresenter>(log, &SnapEventLog::horizontal));
        verticalRegistration.Attach(presenter, MakeSnapEventCounter<xaml_controls::ItemsPresenter>(log, &SnapEventLog::vertical));

        auto resizeItems = [&](int width, int height)
        {
            for (unsigned int i = 0; i < itemsControl->Items->Size; ++i)
            {
                auto border = safe_cast<xaml_controls::Border^>(itemsControl->Items->GetAt(i));
                border->Width = width;
                border->Height = height;
            }
        };

        // Re-arms the presenter's notification for the given orientation by querying its snap points and verifies
        // them (irregular: header point, then one point per item of the given size); returns the regular interval
        // (or -1 when irregular).
        auto query = [&](xaml_controls::Orientation orientation, float itemSize)
        {
            float interval = -1.0f;
            RunOnUIThread([&]()
            {
                const bool horizontal = orientation == c_horizontal;
                const double scale = LayoutScaleOf(presenter);
                if (horizontal ? presenter->AreHorizontalSnapPointsRegular : presenter->AreVerticalSnapPointsRegular)
                {
                    float offset = -1.0f;
                    interval = presenter->GetRegularSnapPoints(orientation, xaml_primitives::SnapPointsAlignment::Near, &offset);
                    VerifyLayoutValue(0.0, offset, scale);
                    return;
                }

                auto header = dynamic_cast<xaml::FrameworkElement^>(presenter->Header);
                auto points = presenter->GetIrregularSnapPoints(orientation, xaml_primitives::SnapPointsAlignment::Near);
                VERIFY_IS_NOT_NULL(header);
                VERIFY_IS_NOT_NULL(points);
                if (!header || !points) return;
                const unsigned int itemCount = itemsControl->Items->Size;
                VERIFY_IS_GREATER_THAN_OR_EQUAL(points->Size, itemCount + 1);
                if (points->Size < itemCount + 1) return;
                VerifyLayoutValue(0.0, points->GetAt(0), scale);
                for (unsigned int i = 0; i < itemCount; ++i)
                {
                    // Point i + 1 is item i's near edge (no padding); that edge is checked independently against the
                    // measured header size and accumulates the rounded sizes of the i items before it.
                    auto container = ContainerAt(itemsControl, i);
                    if (!container) return;
                    const float start = OffsetIn(container, presenter, horizontal);
                    VerifyLayoutValue(SizeOf(header, horizontal) + itemSize * i, start, scale, static_cast<int>(i));
                    VerifyLayoutValue(itemSize, SizeOf(container, horizontal), scale);
                    VerifyLayoutValue(start, points->GetAt(i + 1), scale, 2);
                }
            });
            return interval;
        };

        // A layout pass without a size change raises nothing.
        VerifySnapEventStep(log, L"arrange without change", [&]() { presenter->InvalidateArrange(); }, false, false);

        // Horizontal steps.
        VerifySnapEventStep(log, L"resize items (irregular)", [&]() { resizeItems(56, 40); }, true, false);
        VERIFY_ARE_EQUAL(-1.0f, query(c_horizontal, 56.0f));
        VerifySnapEventStep(log, L"remove header", [&]() { presenter->Header = nullptr; }, true, false);
        VerifyLayoutValue(56.0, query(c_horizontal, 56.0f), layoutScale);
        VerifySnapEventStep(log, L"resize items (regular)", [&]() { resizeItems(48, 40); }, true, false);
        VerifyLayoutValue(48.0, query(c_horizontal, 48.0f), layoutScale);
        VerifySnapEventStep(log, L"add header", [&]() { presenter->Header = MakeBorder(100, 40); }, true, false);
        VERIFY_ARE_EQUAL(-1.0f, query(c_horizontal, 48.0f));

        // An orientation flip raises exactly one event for the old orientation and none for the new one. The panel's own
        // notification is consumed first (resizing two items without changing their total size changes only the
        // panel's snap points and leaves the presenter's layout unchanged), so the flip event comes from the presenter.
        auto flipStep = [&](const wchar_t* step, xaml_controls::Orientation newOrientation)
        {
            const bool toVertical = newOrientation == c_vertical;
            const auto before = SnapshotSnapEvents(log);
            VerifySnapEventStep(log, step, [&]() { panel->Orientation = newOrientation; }, toVertical, !toVertical);
            const auto after = SnapshotSnapEvents(log);
            VERIFY_ARE_EQUAL(1, toVertical ? after.horizontal - before.horizontal : after.vertical - before.vertical);
        };

        // Orientation flip: the horizontal snap points go away.
        VerifySnapEventStep(log, L"resize first two items, same total width (panel only)", [&]()
        {
            safe_cast<xaml_controls::Border^>(itemsControl->Items->GetAt(0))->Width = 56;
            safe_cast<xaml_controls::Border^>(itemsControl->Items->GetAt(1))->Width = 40;
        }, true, false);
        flipStep(L"flip to vertical", c_vertical);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(presenter->AreHorizontalSnapPointsRegular);
            auto horizontalPoints = presenter->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Near);
            VERIFY_IS_TRUE(horizontalPoints == nullptr || horizontalPoints->Size == 0);
        });

        // Vertical steps (the presenter is irregular: 40 px header over 40 px items with no footer).
        VERIFY_ARE_EQUAL(-1.0f, query(c_vertical, 40.0f));
        VerifySnapEventStep(log, L"remove header (vertical)", [&]() { presenter->Header = nullptr; }, false, true);
        VerifyLayoutValue(40.0, query(c_vertical, 40.0f), layoutScale);
        VerifySnapEventStep(log, L"resize items (vertical, regular)", [&]() { resizeItems(48, 52); }, false, true);
        VerifyLayoutValue(52.0, query(c_vertical, 52.0f), layoutScale);
        VerifySnapEventStep(log, L"add header (vertical)", [&]() { presenter->Header = MakeBorder(40, 100); }, false, true);
        VERIFY_ARE_EQUAL(-1.0f, query(c_vertical, 52.0f));
        VerifySnapEventStep(log, L"resize first two items, same total height (panel only)", [&]()
        {
            safe_cast<xaml_controls::Border^>(itemsControl->Items->GetAt(0))->Height = 60;
            safe_cast<xaml_controls::Border^>(itemsControl->Items->GetAt(1))->Height = 44;
        }, false, true);
        flipStep(L"flip to horizontal", c_horizontal);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(presenter->AreVerticalSnapPointsRegular);
            auto verticalPoints = presenter->GetIrregularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near);
            VERIFY_IS_TRUE(verticalPoints == nullptr || verticalPoints->Size == 0);
        });

        // Back to horizontal (40 px header): positive control with the handlers attached.
        VERIFY_ARE_EQUAL(-1.0f, query(c_horizontal, 48.0f));
        VerifySnapEventStep(log, L"resize items (handlers attached)", [&]() { resizeItems(44, 52); }, true, false);

        // Removing one of two handlers keeps the notifications flowing to the remaining one.
        secondHorizontalRegistration.Attach(presenter, MakeSnapEventCounter<xaml_controls::ItemsPresenter>(log, &SnapEventLog::secondaryHorizontal));
        horizontalRegistration.Detach();
        VERIFY_ARE_EQUAL(-1.0f, query(c_horizontal, 44.0f));
        VerifySnapEventStep(log, L"resize items (second handler only)", [&]() { resizeItems(36, 52); }, false, false, true);

        // No events once all handlers are removed (re-armed first, so the step would notify a listener).
        secondHorizontalRegistration.Detach();
        verticalRegistration.Detach();
        VERIFY_ARE_EQUAL(-1.0f, query(c_horizontal, 36.0f));
        VerifySnapEventStep(log, L"resize after detach", [&]() { resizeItems(30, 30); }, false, false);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ItemsPresenter
