// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WrapGridScrollInfoIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace WrapGrid {

    // Item content that, the first time it is measured (inside the hosting WrapGrid's measure pass), asks that
    // WrapGrid to scroll by two lines in both directions.
    ref class WrapGridOffsetRequestingGrid sealed : public xaml_controls::Grid
    {
    internal:
        WrapGridOffsetRequestingGrid() : m_requested(false) {}
        bool m_requested;

    protected:
        virtual wf::Size MeasureOverride(wf::Size availableSize) override
        {
            for (auto parent = xaml_media::VisualTreeHelper::GetParent(this); parent != nullptr && !m_requested; parent = xaml_media::VisualTreeHelper::GetParent(parent))
            {
                if (auto wrapGrid = dynamic_cast<xaml_controls::WrapGrid^>(parent))
                {
                    m_requested = true;
                    wrapGrid->SetHorizontalOffset(2);
                    wrapGrid->SetVerticalOffset(2);
                }
            }
            return xaml_controls::Grid::MeasureOverride(availableSize);
        }
    };

    ref class WrapGridItemInsertedArgs sealed : public wfc::IVectorChangedEventArgs
    {
    internal:
        WrapGridItemInsertedArgs(unsigned int index) : m_index(index) {}

    public:
        virtual property wfc::CollectionChange CollectionChange { wfc::CollectionChange get() { return wfc::CollectionChange::ItemInserted; } }
        virtual property unsigned int Index { unsigned int get() { return m_index; } }

    private:
        unsigned int m_index;
    };

    // An initially empty incremental items source that records each load request and appends the requested number
    // of items when its operation completes.
    ref class WrapGridIncrementalSource sealed : public wfc::IObservableVector<Platform::Object^>, public xaml_data::ISupportIncrementalLoading
    {
    internal:
        WrapGridIncrementalSource() : m_items(ref new Platform::Collections::Vector<Platform::Object^>()), m_hasMoreItems(true), m_requestCount(0), m_lastRequestedCount(0) {}
        unsigned int m_requestCount;
        unsigned int m_lastRequestedCount;

        void AppendItems(unsigned int count)
        {
            for (unsigned int i = 0; i < count; ++i)
            {
                m_items->Append(m_items->Size);
                VectorChanged(this, ref new WrapGridItemInsertedArgs(m_items->Size - 1));
            }
        }

    public:
        virtual property bool HasMoreItems { bool get() { return m_hasMoreItems; } }
        virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int count);

        virtual event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged;
        virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }
        virtual property unsigned int Size { unsigned int get() { return m_items->Size; } }
        virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
        virtual wfc::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
        virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
        virtual void SetAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void InsertAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
        virtual void Append(Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
        virtual void Clear() { throw ref new Platform::NotImplementedException(); }
        virtual void ReplaceAll(const Platform::Array<Platform::Object^>^) { throw ref new Platform::NotImplementedException(); }

    private:
        Platform::Collections::Vector<Platform::Object^>^ m_items;
        bool m_hasMoreItems;
    };

    // Completes later on the UI thread, after appending the requested items to its source.
    ref class WrapGridLoadOperation sealed : public wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>
    {
    internal:
        WrapGridLoadOperation(WrapGridIncrementalSource^ source, unsigned int count) : m_source(source), m_count(count), m_status(wf::AsyncStatus::Started) {}

    public:
        virtual property wf::AsyncOperationCompletedHandler<xaml_data::LoadMoreItemsResult>^ Completed
        {
            wf::AsyncOperationCompletedHandler<xaml_data::LoadMoreItemsResult>^ get() { return m_completed; }
            void set(wf::AsyncOperationCompletedHandler<xaml_data::LoadMoreItemsResult>^ value)
            {
                m_completed = value;
                WrapGridLoadOperation^ self = this;
                TestServices::WindowHelper->CurrentDispatcher->TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Normal,
                    ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([self]() { self->Complete(); }));
            }
        }
        virtual xaml_data::LoadMoreItemsResult GetResults()
        {
            xaml_data::LoadMoreItemsResult result;
            result.Count = m_status == wf::AsyncStatus::Completed ? m_count : 0;
            return result;
        }
        virtual property unsigned int Id { unsigned int get() { return 1; } }
        virtual property wf::AsyncStatus Status { wf::AsyncStatus get() { return m_status; } }
        virtual property wf::HResult ErrorCode { wf::HResult get() { wf::HResult result; result.Value = S_OK; return result; } }
        virtual void Cancel() {}
        virtual void Close() {}

    private:
        void Complete()
        {
            m_source->AppendItems(m_count);
            m_status = wf::AsyncStatus::Completed;
            auto completed = m_completed;
            m_completed = nullptr;
            if (completed)
            {
                completed(this, m_status);
            }
        }

        WrapGridIncrementalSource^ m_source;
        unsigned int m_count;
        wf::AsyncStatus m_status;
        wf::AsyncOperationCompletedHandler<xaml_data::LoadMoreItemsResult>^ m_completed;
    };

    wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ WrapGridIncrementalSource::LoadMoreItemsAsync(unsigned int count)
    {
        ++m_requestCount;
        m_lastRequestedCount = count;
        m_hasMoreItems = false;
        return ref new WrapGridLoadOperation(this, count);
    }

    namespace
    {
        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ";
        const wchar_t c_horizontalScrolling[] = L" ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto'"
            L" ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled' ";

        // A GridView (no item container transitions) whose items host is a WrapGrid with the given attributes.
        xaml_controls::GridView^ CreateGridView(const std::wstring& gridViewAttributes, const std::wstring& panelAttributes)
        {
            const std::wstring markup = L"<GridView" + std::wstring(c_xmlns) + gridViewAttributes +
                L"><GridView.ItemContainerTransitions><TransitionCollection/></GridView.ItemContainerTransitions>"
                L"<GridView.ItemsPanel><ItemsPanelTemplate><WrapGrid " + panelAttributes + L"/></ItemsPanelTemplate></GridView.ItemsPanel></GridView>";
            return safe_cast<xaml_controls::GridView^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        }

        xaml_controls::WrapGrid^ GetWrapGrid(xaml_controls::ItemsControl^ itemsControl)
        {
            return dynamic_cast<xaml_controls::WrapGrid^>(itemsControl->ItemsPanelRoot);
        }
    }

    bool WrapGridScrollInfoIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WrapGridScrollInfoIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // A WrapGrid's own offsets are in lines along its scrolling direction (one 50 px row or column per line). A
    // fractional offset within a line is kept; an offset past the end of the extent and any offset across the
    // scrolling direction are clamped to the scrollable range. Requests made while the WrapGrid measures are ignored.
    void WrapGridScrollInfoIntegrationTests::VerifyFractionalOffsetsWithinALine()
    {
        TestCleanupWrapper cleanup;
        for (const bool horizontal : { false, true })
        {
            LOG_OUTPUT(L"WrapGrid scrolling %s.", horizontal ? L"horizontally" : L"vertically");
            xaml_controls::GridView^ gridView = nullptr;
            WrapGridOffsetRequestingGrid^ requester = nullptr;
            RunOnUIThread([&]()
            {
                gridView = CreateGridView(std::wstring(L"Width='300' Height='300'") + (horizontal ? c_horizontalScrolling : L""),
                    horizontal ? L"Orientation='Vertical' ItemWidth='50' ItemHeight='50'" : L"Orientation='Horizontal' ItemWidth='50' ItemHeight='50'");
                requester = ref new WrapGridOffsetRequestingGrid();
                requester->Width = 40;
                requester->Height = 40;
                gridView->Items->Append(requester);
                for (int i = 1; i < 60; ++i)
                {
                    gridView->Items->Append(i);
                }
                TestServices::WindowHelper->WindowContent = gridView;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool requested = false;
            double afterLayout[2] = { -1, -1 };
            double extent[2] = { -1, -1 };
            double viewport[2] = { -1, -1 };
            RunOnUIThread([&]()
            {
                requested = requester->m_requested;
                auto wrapGrid = GetWrapGrid(gridView);
                if (wrapGrid)
                {
                    afterLayout[0] = wrapGrid->HorizontalOffset;
                    afterLayout[1] = wrapGrid->VerticalOffset;
                    extent[0] = wrapGrid->ExtentWidth;
                    extent[1] = wrapGrid->ExtentHeight;
                    viewport[0] = wrapGrid->ViewportWidth;
                    viewport[1] = wrapGrid->ViewportHeight;
                }
            });
            LOG_OUTPUT(L"Extent %.3f x %.3f, viewport %.3f x %.3f.", extent[0], extent[1], viewport[0], viewport[1]);
            VERIFY_IS_TRUE(requested);
            // The requests made during the measure pass did not scroll.
            VerifyNear(0, afterLayout[0], L"horizontal offset after layout", 0.001);
            VerifyNear(0, afterLayout[1], L"vertical offset after layout", 0.001);

            // Sets the offset along (or across) the scrolling direction; returns it after layout.
            const int along = horizontal ? 0 : 1;
            double immediate = -1;
            auto request = [&](double value, int axis)
            {
                double result = -1;
                RunOnUIThread([&]()
                {
                    auto wrapGrid = GetWrapGrid(gridView);
                    if (wrapGrid)
                    {
                        axis == 0 ? wrapGrid->SetHorizontalOffset(value) : wrapGrid->SetVerticalOffset(value);
                        immediate = axis == 0 ? wrapGrid->HorizontalOffset : wrapGrid->VerticalOffset;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    auto wrapGrid = GetWrapGrid(gridView);
                    result = !wrapGrid ? -1 : axis == 0 ? wrapGrid->HorizontalOffset : wrapGrid->VerticalOffset;
                });
                LOG_OUTPUT(L"Requested %.3f on axis %d: %.3f immediately, %.3f after layout.", value, axis, immediate, result);
                return result;
            };

            const double end = extent[along] - viewport[along];
            VERIFY_IS_GREATER_THAN_OR_EQUAL(end, 2.0);
            VerifyNear(0.5, request(0.5, along), L"offset within the first line", 0.001);
            bool firstItemRealized = false;
            RunOnUIThread([&]() { firstItemRealized = gridView->ContainerFromIndex(0) != nullptr; });
            VERIFY_IS_TRUE(firstItemRealized);
            VerifyNear(2, request(2, along), L"offset after layout (positive control)", 0.001);
            VerifyNear(end, request(end, along), L"end offset", 0.001);
            const double delta = (std::min)(0.25, (std::floor(end) + 1 - end) / 2);
            VerifyNear(end, request(end + delta, along), L"fractional offset past the end", 0.001);
            const int across = 1 - along;
            VerifyNear((std::max)(0.0, (std::min)(2.0, extent[across] - viewport[across])), request(2, across), L"offset across the scrolling direction", 0.001);
            // The across offset is coerced into the scrollable range as soon as it is set.
            VERIFY_IS_LESS_THAN_OR_EQUAL(immediate, (std::max)(0.0, extent[across] - viewport[across]) + 0.001);
        }

        // Without ItemWidth, rows of items wider than the GridView: with horizontal scrolling enabled the items keep
        // their width instead of being clamped to the viewport, and the GridView scrolls horizontally.
        xaml_controls::GridView^ wideItems = nullptr;
        RunOnUIThread([&]()
        {
            wideItems = CreateGridView(L"Width='300' Height='300' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto'", L"Orientation='Horizontal'");
            for (int i = 0; i < 5; ++i)
            {
                auto rectangle = ref new xaml_shapes::Rectangle();
                rectangle->Width = 400;
                rectangle->Height = 50;
                wideItems->Items->Append(rectangle);
            }
            TestServices::WindowHelper->WindowContent = wideItems;
        });
        TestServices::WindowHelper->WaitForIdle();
        double containerWidth = -1;
        double scrollableWidth = -1;
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml::UIElement^>(wideItems->ContainerFromIndex(0));
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(wideItems, L"ScrollViewer"));
            containerWidth = container ? container->DesiredSize.Width : -1;
            scrollableWidth = scrollViewer ? scrollViewer->ScrollableWidth : -1;
        });
        LOG_OUTPUT(L"Wide item container width %.2f, scrollable width %.2f.", containerWidth, scrollableWidth);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(containerWidth, 400.0);
        VERIFY_IS_GREATER_THAN(scrollableWidth, 0.0);
    }

    // 60x60 items in columns of 3 (Orientation='Vertical'), 150 items = 50 columns, horizontal scrolling.
    void WrapGridScrollInfoIntegrationTests::VerifyScrollIntoViewOnHorizontallyScrollingWrapGrid()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::GridView^ gridView = nullptr;
        RunOnUIThread([&]()
        {
            gridView = CreateGridView(std::wstring(L"Width='300' Height='200'") + c_horizontalScrolling, L"Orientation='Vertical' MaximumRowsOrColumns='3' ItemWidth='60' ItemHeight='60'");
            for (int i = 0; i < 150; ++i)
            {
                gridView->Items->Append(i);
            }
            TestServices::WindowHelper->WindowContent = gridView;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct View { double offset; double left; double width; double viewportLines; };
        auto scrollIntoView = [&](int index, xaml_controls::ScrollIntoViewAlignment alignment)
        {
            View view = { -1, -1, -1, -1 };
            RunOnUIThread([&]() { gridView->ScrollIntoView(gridView->Items->GetAt(index), alignment); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(gridView, L"ScrollViewer"));
                auto container = dynamic_cast<xaml::UIElement^>(gridView->ContainerFromIndex(index));
                auto wrapGrid = GetWrapGrid(gridView);
                if (scrollViewer && container && wrapGrid)
                {
                    view.offset = scrollViewer->HorizontalOffset;
                    view.width = scrollViewer->ActualWidth;
                    view.left = PositionIn(container, scrollViewer).X;
                    view.viewportLines = wrapGrid->ViewportWidth;
                }
            });
            LOG_OUTPUT(L"Item %d: offset %.3f, left %.2f, width %.2f, viewport %.3f lines.", index, view.offset, view.left, view.width, view.viewportLines);
            return view;
        };

        // A visible item does not scroll; it gives the leading edge of the viewport.
        const View start = scrollIntoView(0, xaml_controls::ScrollIntoViewAlignment::Default);
        VERIFY_IS_GREATER_THAN(start.width, 0.0);
        const double leadingEdge = start.left;
        const double trailingEdge = leadingEdge + start.viewportLines * 60;
        VERIFY_IS_LESS_THAN_OR_EQUAL(trailingEdge, start.width + 1);

        // Leading: column 30 starts at the leading edge.
        const View leading = scrollIntoView(90, xaml_controls::ScrollIntoViewAlignment::Leading);
        VerifyNear(leadingEdge, leading.left, L"Leading: item 90 left edge", 1.0);
        VERIFY_IS_GREATER_THAN(leading.offset, start.offset);

        // Insertion indexes take a point in the scrolled panel's coordinates: the leading half of item 94
        // (column 31, row 1) inserts between 93 and 94.
        int first = -2;
        int second = -2;
        wf::Point probe(-1, -1);
        RunOnUIThread([&]()
        {
            auto wrapGrid = GetWrapGrid(gridView);
            auto container = dynamic_cast<xaml::UIElement^>(gridView->ContainerFromIndex(94));
            if (wrapGrid && container)
            {
                probe = PositionIn(container, wrapGrid);
                dynamic_cast<xaml_controls::IInsertionPanel^>(wrapGrid)->GetInsertionIndexes(wf::Point(probe.X + 10, probe.Y + 10), &first, &second);
            }
        });
        LOG_OUTPUT(L"Item 94 at (%.2f, %.2f): insertion indexes %d, %d.", probe.X, probe.Y, first, second);
        VERIFY_ARE_EQUAL(93, first);
        VERIFY_ARE_EQUAL(94, second);

        // Default, item to the right: column 46 ends at the trailing edge.
        const View right = scrollIntoView(140, xaml_controls::ScrollIntoViewAlignment::Default);
        VerifyNear(trailingEdge, right.left + 60, L"Default: item 140 right edge", 1.0);
        VERIFY_IS_GREATER_THAN(right.offset, leading.offset);

        // Default, item to the left: column 1 starts at the leading edge.
        const View left = scrollIntoView(3, xaml_controls::ScrollIntoViewAlignment::Default);
        VerifyNear(leadingEdge, left.left, L"Default: item 3 left edge", 1.0);
        VERIFY_IS_LESS_THAN(left.offset, right.offset);

        // Default, visible item (column 2): no scrolling.
        const View visible = scrollIntoView(7, xaml_controls::ScrollIntoViewAlignment::Default);
        VerifyNear(left.offset, visible.offset, L"Default: offset for a visible item", 0.001);
        VerifyNear(leadingEdge + 60, visible.left, L"Default: item 7 left edge", 1.0);

        // Default, item exactly one line left of the viewport (column 0): scrolls back to the leading edge.
        const View back = scrollIntoView(1, xaml_controls::ScrollIntoViewAlignment::Default);
        VerifyNear(leadingEdge, back.left, L"Default: item 1 left edge", 1.0);
        VERIFY_IS_LESS_THAN(back.offset, visible.offset);
    }

    // Empty incremental source, IncrementalLoadingTrigger=None, DataFetchSize=2 (pages), a 300x200 GridView.
    void WrapGridScrollInfoIntegrationTests::VerifyLoadMoreItemsUsesWrapGridPageSize()
    {
        TestCleanupWrapper cleanup;
        for (const bool itemSizeSet : { false, true })
        {
            xaml_controls::GridView^ gridView = nullptr;
            WrapGridIncrementalSource^ source = nullptr;
            RunOnUIThread([&]()
            {
                // 70 x 45 cells do not divide the panel evenly, so a page includes partially visible rows and columns.
                gridView = CreateGridView(L"Width='300' Height='200' IncrementalLoadingTrigger='None' DataFetchSize='2'",
                    itemSizeSet ? L"Orientation='Horizontal' ItemWidth='70' ItemHeight='45'" : L"Orientation='Horizontal'");
                source = ref new WrapGridIncrementalSource();
                gridView->ItemsSource = source;
                TestServices::WindowHelper->WindowContent = gridView;
            });
            TestServices::WindowHelper->WaitForIdle();

            unsigned int before = 100;
            unsigned int after = 0;
            unsigned int requested = 0;
            double width = 0;
            double height = 0;
            RunOnUIThread([&]()
            {
                auto wrapGrid = GetWrapGrid(gridView);
                width = wrapGrid ? wrapGrid->ActualWidth : 0;
                height = wrapGrid ? wrapGrid->ActualHeight : 0;
                before = source->m_requestCount;
                // The returned operation is not awaited: only the data source's request is observed.
                gridView->LoadMoreItemsAsync();
                after = source->m_requestCount;
                requested = source->m_lastRequestedCount;
            });
            TestServices::WindowHelper->WaitForIdle();

            unsigned int itemCount = 0;
            wf::Point firstItem(-1, -1);
            RunOnUIThread([&]()
            {
                itemCount = gridView->Items->Size;
                auto container = dynamic_cast<xaml::UIElement^>(gridView->ContainerFromIndex(0));
                auto wrapGrid = GetWrapGrid(gridView);
                if (container && wrapGrid)
                {
                    firstItem = PositionIn(container, wrapGrid);
                }
            });
            LOG_OUTPUT(L"Item size set: %d; panel %.2f x %.2f; requests %u -> %u; requested %u; items %u.", itemSizeSet, width, height, before, after, requested, itemCount);
            VERIFY_ARE_EQUAL(0u, before);
            VERIFY_ARE_EQUAL(1u, after);
            VERIFY_ARE_EQUAL(requested, itemCount);
            VerifyNear(0, firstItem.X, L"first item X", 0.001);
            VerifyNear(0, firstItem.Y, L"first item Y", 0.001);
            if (itemSizeSet)
            {
                VERIFY_IS_GREATER_THAN_OR_EQUAL(width, 70.0);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(height, 45.0);
                VERIFY_ARE_EQUAL(static_cast<unsigned int>(2 * std::ceil(height / 45) * std::ceil(width / 70)), requested);
            }
            else
            {
                // No item has been measured and no item size is set: the list falls back to a single item.
                VERIFY_ARE_EQUAL(1u, requested);
            }
        }
    }

} } } } } }