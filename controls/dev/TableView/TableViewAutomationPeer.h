// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TableView.h"
#include "TableViewAutomationPeer.g.h"

#include <vector>

class TableViewAutomationPeer :
    public ReferenceTracker<TableViewAutomationPeer, winrt::implementation::TableViewAutomationPeerT, winrt::IScrollProvider>
{
public:
    TableViewAutomationPeer(winrt::TableView const& owner);

    // IAutomationPeerOverrides
    winrt::IInspectable GetPatternCore(winrt::PatternInterface const& patternInterface);
    hstring GetClassNameCore();
    winrt::AutomationControlType GetAutomationControlTypeCore();
    winrt::Rect GetBoundingRectangleCore();

    // IGridProvider / ITableProvider expose visible logical columns.
    // Headers remain semantic cell names even when the header strip is hidden.
    int32_t RowCount();
    int32_t ColumnCount();
    winrt::IRawElementProviderSimple GetItem(int32_t row, int32_t column);

    // ITableProvider — TableView has column headers but no row-header concept.
    winrt::RowOrColumnMajor RowOrColumnMajor();
    winrt::com_array<winrt::IRawElementProviderSimple> GetRowHeaders();
    winrt::com_array<winrt::IRawElementProviderSimple> GetColumnHeaders();

    // ISelectionProvider — row-scoped, single selection.
    winrt::com_array<winrt::IRawElementProviderSimple> GetSelection();
    bool CanSelectMultiple();
    bool IsSelectionRequired();

    // IScrollProvider — delegates to the body ScrollViewer's provider; see SetScrollPercent.
    bool HorizontallyScrollable();
    double HorizontalScrollPercent();
    double HorizontalViewSize();
    bool VerticallyScrollable();
    double VerticalScrollPercent();
    double VerticalViewSize();
    void Scroll(winrt::ScrollAmount const& horizontalAmount, winrt::ScrollAmount const& verticalAmount);
    void SetScrollPercent(double horizontalPercent, double verticalPercent);

    // IItemContainerProvider — lets AT clients enumerate beyond realized rows.
    winrt::IRawElementProviderSimple FindItemByProperty(
        winrt::IRawElementProviderSimple const& startAfter,
        winrt::AutomationProperty const& property,
        winrt::IInspectable const& value);

    // Internal — raised by TableView when a programmatic shaping verb rewrote the projection.
    // A reshape has no input event behind it, so this is the only signal an AT client gets that
    // the rows it cached are stale.
    void RaiseStructureChangedForSortChange();
    void RaiseStructureChangedForVirtualizationReset();
    // Expanding or collapsing a group adds or removes whole runs of rows, so every cached child
    // of the TableView peer may be stale.
    void RaiseStructureChangedForGroupExpansion();
    // Column add/remove/hide changes every row's cells and the header band.
    void RaiseStructureChangedForColumnsChange();

    // Internal — the single source of column-header peer identity, shared with
    // TableViewCellAutomationPeer::GetColumnHeaderItems.
    winrt::AutomationPeer GetOrCreateColumnHeaderPeer(
        winrt::TableView const& tableView,
        winrt::TableViewColumn const& column);

    static winrt::AutomationPeer CreateRowItemPeerInternal(winrt::TableView const& table, winrt::TableViewRow const& row);
    void CaptureRowItemExpansionStates();
    void ProcessRowItemExpansionStates(bool raiseEvents);
    void RaiseRowItemExpansionEvents();

private:
    // One peer per column, kept alive for as long as the column stays in Columns(). Each call
    // to GetColumnHeaders must hand back the same provider for a given column.
    struct ColumnHeaderPeerCacheEntry
    {
        ColumnHeaderPeerCacheEntry(
            ITrackerHandleManager const* owner,
            winrt::TableViewColumn const& headerColumn,
            winrt::AutomationPeer const& headerPeer)
            : column(winrt::make_weak(headerColumn))
            , peer(owner, headerPeer)
        {
        }

        winrt::weak_ref<winrt::TableViewColumn> column{ nullptr };
        tracker_ref<winrt::AutomationPeer> peer;
    };

    void RaiseStructureChanged(winrt::AutomationStructureChangeType const& structureChangeType);
    com_ptr<TableView> GetImpl();
    winrt::AutomationPeer GetOrCreateSelectedItemPeer(TableView& table, winrt::IInspectable const& item, int32_t index, bool create);
    // Container-free peers for rows and cells realized only to answer FindItemByProperty or GetItem.
    // The realized row is released as the call returns, so a provider tied to it would go stale.
    winrt::AutomationPeer GetOrCreateEnumeratedItemPeer(TableView& table, int32_t index);
    void TrackRowItemPeer(winrt::AutomationPeer const& peer);
    std::vector<winrt::AutomationPeer> LiveRowItemPeers() const;
    winrt::AutomationPeer GetOrCreateCellItemPeer(TableView& table, int32_t index, winrt::TableViewColumn const& column);
    winrt::IScrollProvider GetBodyScrollProvider();
    winrt::IScrollProvider BodyScrollProvider();
    bool IsLastRowAtBottom();

    uint32_t m_scrollRequest{ 0 };

    std::vector<ColumnHeaderPeerCacheEntry> m_columnHeaderPeerCache;
    // Peers for unrealized selected rows, so repeated GetSelection calls return the same provider.
    std::vector<tracker_ref<winrt::AutomationPeer>> m_selectedItemPeerCache;
    // Recently handed-out enumerated row and cell peers, so a repeated lookup returns the same provider.
    std::vector<tracker_ref<winrt::AutomationPeer>> m_enumeratedItemPeerCache;
    // Clients can retain virtual peers after they leave the bounded lookup caches.
    std::vector<winrt::weak_ref<winrt::AutomationPeer>> m_rowItemPeers;
    std::vector<tracker_ref<winrt::AutomationPeer>> m_cellItemPeerCache;
};
