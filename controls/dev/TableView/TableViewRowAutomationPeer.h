// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TableViewRow.h"
#include "TableViewRowAutomationPeer.g.h"
#include "TableViewAutomationHelpers.h"

#include <functional>
#include <vector>

class TableView;
struct TableViewRowInfo;

class TableViewRowAutomationPeer :
    public ReferenceTracker<TableViewRowAutomationPeer, winrt::implementation::TableViewRowAutomationPeerT, winrt::IVirtualizedItemProvider>
{
public:
    TableViewRowAutomationPeer(winrt::TableViewRow const& owner);

    // IAutomationPeerOverrides
    hstring GetClassNameCore();
    winrt::AutomationControlType GetAutomationControlTypeCore();
    winrt::IInspectable GetPatternCore(winrt::PatternInterface const& patternInterface);

    // IAutomationPeerOverrides. Routes through TableView so focus and stale checks apply to a row
    // style or template ContextFlyout too; falls back to the framework when TableView shows nothing.
    void ShowContextMenuCore();

    // A TableViewRow is a Control with no content of its own, so the base peer computes no name
    // and AT announces a bare "data item". Compose the visible cell texts instead.
    hstring GetNameCore();

    // Rows are virtualized: UIA only ever sees the realized window, so the control has to supply
    // "row i of n" on the same flat basis as IGridProvider. A tree row reports its position
    // within its sibling set instead.
    int32_t GetPositionInSetCore();
    int32_t GetSizeOfSetCore();
    // By row index, so the data-item peer of an unrealized row reports what its realized row would.
    static int32_t PositionInSetAt(winrt::TableView const& tableView, int32_t rowIndex);
    static int32_t SizeOfSetAt(winrt::TableView const& tableView, int32_t rowIndex);
    static int32_t LevelAt(winrt::TableView const& tableView, int32_t rowIndex);
    // The row metadata of a tree row (IsExpandable, IsExpanded); false for any other row.
    static bool TryGetTreeRowInfoAt(winrt::TableView const& tableView, int32_t rowIndex, TableViewRowInfo& info);

    // Expose direct cell wrappers only to avoid deep, costly UIA subtree walks.
    winrt::IVector<winrt::AutomationPeer> GetChildrenCore();

    // ISelectionItemProvider — the row reports state the owning TableView holds; it never keeps
    // its own copy, because rows are recycled.
    bool IsSelected();
    winrt::IRawElementProviderSimple SelectionContainer();
    void AddToSelection();
    void RemoveFromSelection();
    void Select();

    // Shared with the data-item peer for an unrealized selected row, so both enforce the same checks.
    // Callers check the enabled state (which can run app code) before resolving the table and row.
    enum class SelectionItemAction { Add, Remove, Select };
    static void ThrowIfSelectionItemNotEnabled(bool isEnabled);
    static void ApplySelectionItemActionAt(SelectionItemAction action, winrt::TableView const& tableView, int32_t rowIndex);

    // IVirtualizedItemProvider — available only after the realized row has been recycled out.
    void Realize();
    // Creates the row at rowIndex and brings it into view (UIA Realize only, never a read). Throws
    // ElementNotAvailable when it cannot, or when the row is not the expected one.
    static void RealizeRowAt(
        winrt::TableView const& tableView,
        int32_t rowIndex,
        std::function<bool(winrt::TableViewRow const&)> const& isExpectedRow);

    // Single source of cell-peer identity for GetChildrenCore and Grid.GetItem; UIA compares
    // providers by identity.
    winrt::AutomationPeer GetOrCreateCellPeer(winrt::FrameworkElement const& cell);
    bool CanReuseForRowItem(winrt::TableViewRow const& row, winrt::TableView const& tableView);
    void TrackCurrentRowItem(winrt::TableViewRow const& row, winrt::TableView const& tableView);
    void DropCellPeerCache();

    // IExpandCollapseProvider — hierarchical rows only. A leaf reports LeafNode rather than the
    // pattern being withdrawn, matching TableViewGroupHeaderAutomationPeer.
    winrt::ExpandCollapseState ExpandCollapseState();
    void Expand();
    void Collapse();

    // IAutomationPeerOverrides3. Level is the row's 1-based tree depth, or its nested group depth.
    int32_t GetLevelCore();

    // Raised by the owning row on expansion change so clients don't read stale state.
    void RaiseExpandCollapseAutomationEvent(winrt::ExpandCollapseState oldState, winrt::ExpandCollapseState newState);
    // After a toggle the table applied by re-realizing rows: raises the change unless this peer already reported it.
    void RaiseExpandCollapseIfUnreported(winrt::ExpandCollapseState oldState, winrt::ExpandCollapseState newState);

    // Raised by the owning row on every hierarchy restamp. Clients cache Level/PositionInSet/
    // SizeOfSet, so a reparent or sibling insert must notify; compares against the last values
    // this peer reported and raises only for the ones that moved.
    void RaiseHierarchyPositionChanged();

    void ResetReportedHierarchyState();

private:
    int32_t ComputeLevel();
    int32_t ComputePositionInSet();
    int32_t ComputeSizeOfSet();

    // Last values handed to a client through the Get*Core overrides; -1 until first read.
    int32_t m_lastReportedLevel{ -1 };
    int32_t m_lastReportedPositionInSet{ -1 };
    int32_t m_lastReportedSizeOfSet{ -1 };
    std::optional<winrt::ExpandCollapseState> m_lastReportedExpandCollapseState;

    // The owning TableView, or null once the row has been recycled out of the tree.
    winrt::TableView GetOwningTableView();
    // This row's index in the owner's ItemsSource index space, or -1 when unrealized.
    int32_t GetRowIndex();
    void ApplySelectionItemAction(SelectionItemAction action);
    bool IsVirtualized();
    void RealizeCore();
    winrt::IInspectable GetTrackedItem() const;
    int32_t GetTrackedItemIndex(winrt::TableView const& tableView);
    int32_t GetItemOccurrenceAtIndex(winrt::TableView const& tableView, winrt::IInspectable const& item, int32_t targetIndex);
    bool IsTrackedRow(winrt::TableViewRow const& row, winrt::TableView const& tableView);
    void TrackRowItem(winrt::TableViewRow const& row, winrt::TableView const& tableView);
    // Joins the visible cells' display text in visual order.
    static std::wstring ComposeCellTexts(
        TableViewRow* rowImpl,
        winrt::Panel const& cellsHost,
        bool allowPeerCreation);

    // Dead cell entries stay cached until the next prune during child enumeration or peer lookup.
    struct CellPeerCacheEntry
    {
        CellPeerCacheEntry(
            ITrackerHandleManager const* owner,
            winrt::FrameworkElement const& cellElement,
            winrt::AutomationPeer const& cellPeer)
            : cell(winrt::make_weak(cellElement))
            , peer(owner, cellPeer)
        {
        }

        winrt::weak_ref<winrt::FrameworkElement> cell{ nullptr };
        tracker_ref<winrt::AutomationPeer> peer;
    };

    std::vector<CellPeerCacheEntry> m_cellPeerCache;
    winrt::weak_ref<winrt::TableView> m_lastOwningTable{ nullptr };
    TableViewTrackedItemIdentity m_item;
    int32_t m_lastKnownRowIndex{ -1 };
    int32_t m_trackedItemOccurrence{ -1 };
    winrt::TableViewRow GetRow() const;
    bool IsHierarchicalRow() const;
    // Passed to the owner unresolved so it stays idempotent.
    void SetExpansion(bool expand);
    static bool IsTreeRowInfo(TableView* tableImpl, int32_t rowIndex, TableViewRowInfo& info);
    // Sibling-set position/size. False when not a tree row (UIA gets 0, "unknown").
    static bool TryGetTreeSetAt(winrt::TableView const& tableView, int32_t rowIndex, int32_t& positionInSet, int32_t& sizeOfSet);
};
