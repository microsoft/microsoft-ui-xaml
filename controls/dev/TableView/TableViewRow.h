// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "TableViewRow.g.h"
#include "TableViewContextMenu.h"
#include "TableViewRow.properties.h"

#include <optional>
#include <vector>

class TableViewRow :
    public ReferenceTracker<TableViewRow, winrt::implementation::TableViewRowT>,
    public TableViewRowProperties
{
public:
    struct TerminalGridLineSuppressionState
    {
        bool suppressTrailing{ false };
        bool suppressBottom{ false };
    };

    TableViewRow();

    // IFrameworkElement overrides
    void OnApplyTemplate();
    // Mark the row's layout for TableView::IsInLayoutCallback.
    winrt::Size MeasureOverride(winrt::Size const& availableSize);
    winrt::Size ArrangeOverride(winrt::Size const& finalSize);
    winrt::AutomationPeer OnCreateAutomationPeer();

    // Use the Control virtual signatures; event-handler overloads break the ABI shim.
    void OnPointerEntered(winrt::PointerRoutedEventArgs const& args);
    void OnPointerExited(winrt::PointerRoutedEventArgs const& args);
    void OnPointerPressed(winrt::PointerRoutedEventArgs const& args);
    void OnPointerReleased(winrt::PointerRoutedEventArgs const& args);
    void OnPointerCaptureLost(winrt::PointerRoutedEventArgs const& args);
    void OnPointerCanceled(winrt::PointerRoutedEventArgs const& args);
    // Keeps the body one tab stop, and expands a tree row's subtree; see the definition.
    void OnKeyDown(winrt::KeyRoutedEventArgs const& args);

    // Updates the weak owner ref, column subscription, and realized cells. Both return true when the
    // cell rebuild also refreshed the row chrome (grid lines and row background).
    // rebuildCells=false skips the rebuild (recycle-out keeps the realized cells for the restamp).
    bool SetOwningTableViewInternal(winrt::TableView const& owner, bool rebuildCells = true);
    // skipIfCellsCurrent: skip when the DataContext change that just re-bound this row rebuilt the cells.
    bool EnsureOwningTableViewInternal(winrt::TableView const& owner, bool skipIfCellsCurrent = false);
    void SyncItemAutomationPeer(winrt::AutomationPeer const& rowPeer, bool newBinding);

    // Rewire realized rows when the owner keeps the same identity but Columns changes.
    void RefreshColumnsSubscriptionInternal();

    // Typed accessor for the owning TableView.
    winrt::TableView GetOwningTableView();
    bool IsContextMenuTargetCurrent(TableViewDetails::ContextMenuTarget const& target) const;
    // Row automation peer ShowContextMenu. False when TableView left it alone, so the peer falls
    // back to the framework (TableView.ContextFlyout and ancestors).
    bool ShowContextMenuFromPeer();

    void RefreshGridLines();
    void SetTerminalGridLineSuppression(TerminalGridLineSuppressionState state, bool refresh = true);
    void RefreshRowBackground();
    void RefreshVisualState();

    // Owner-only writer for the read-only IsSelected DP. Selection is owned by the TableView, so
    // this is the main entry point that both publishes the DP and re-enters the CommonStates VSM
    // with transitions. The only other writer is the recycle path in SetOwningTableViewInternal,
    // which clears it without transitions.
    void SetIsSelectedInternal(bool isSelected);

    // Owner-only writer for the read-only hierarchy DPs. level is the 0-based tree depth; a row that is not a tree row
    // (flat and grouped sources) is cleared with isTreeRow false and Level 0.
    void SetHierarchyStateInternal(bool isTreeRow, int32_t level, bool isExpandable, bool isExpanded);
    // The tree row's own keys (*), with the modifier state given; true when handled.
    bool TryHandleTreeRowKey(winrt::VirtualKey key, bool isControlDown, bool isShiftDown, bool isMenuDown);
    // The chevron's press and release-inside by one pointer (the pointer handlers, and TableViewTestHooks); the release
    // toggles the row only after a press on it by the same pointer. True when the press or release was the chevron's.
    bool BeginExpanderGutterPress(uint32_t pointerId);
    bool EndExpanderGutterPress(uint32_t pointerId);
    // The pointer left the chevron or lost capture: only the pointer that pressed it drops the press.
    void CancelExpanderGutterPress(uint32_t pointerId) noexcept;
    // A row of a tree (hierarchical) source, at any Level.
    bool IsTreeRow() const noexcept { return m_isTreeRow; }

    // Re-applies indent and chevron; template apply and cell rebuild both discard prior layout.
    void ApplyHierarchyAffordance();
    // The chevron gutter, loaded on first use.
    winrt::FrameworkElement EnsureExpanderGutter();
    void ApplyHierarchyIndentToCells();
    // Overload taking a pre-resolved indent, avoiding a second TableViewRowIndentSize lookup.
    void ApplyHierarchyIndentToCells(double indent);
    double HierarchyIndent();

    // ExpandCollapsePattern state: LeafNode unless an expandable tree row.
    winrt::ExpandCollapseState HierarchyExpandCollapseState();
    // A cleared row forgets its item; prepared again for it, it counts as a new item. A press on its chevron ends with it.
    void ReleaseHierarchyStamp()
    {
        m_hierarchyStampedItem.set(nullptr);
        m_isGutterPressed = false;
    }

    // Used by automation peers to enumerate live cells after template application.
    winrt::Panel GetCellsHostPanelInternal() const { return m_cellsHost.get(); }
    winrt::FrameworkElement GetLastVisibleCellInternal() const;
    winrt::TableViewColumn GetCellOwningColumn(const winrt::UIElement& cellElement) const;

    // ----- Cell-level keyboard focus -----
    //
    // Cells are the UIA focus targets; these are the row-side helpers the control drives.

    // Visible-cell coordinates match TableViewCellAutomationPeer::Column.
    int32_t GetVisibleCellCountInternal() const;

    winrt::UIElement GetVisibleCellInternal(int32_t visibleColumnIndex) const;

    int32_t GetVisibleCellIndexInternal(const winrt::UIElement& cell) const;

    winrt::UIElement FindOwnCellInternal(const winrt::DependencyObject& element, bool requireExact) const;

    // Focuses a visible cell after drilling to cell level; falls back to the row if needed.
    bool FocusVisibleCellInternal(int32_t visibleColumnIndex, winrt::FocusState state);

    // Hosting focusable content, or carrying a tooltip. Only these take keyboard focus.
    bool IsCellActionableInternal(const winrt::UIElement& cell) const;
    // First actionable cell from startVisibleIndex (inclusive) in step's direction; -1 when none.
    int32_t FindActionableCellInternal(int32_t startVisibleIndex, int32_t step) const;

    // Switches the ARIA treegrid body between row level and cell level; see the definition for why
    // this has to move IsTabStop.
    void SetCellLevelInternal(bool isCellLevel);
    bool IsCellLevelInternal() const noexcept { return m_isCellLevel; }
    // Makes the row focusable before the pop-out path disarms cells.
    void EnableRowFocusInternal();

    void RefreshFrozenColumnLayout(double horizontalOffset, double leadingFrozenWidth);
    void SyncExpanderGutterWithLeadCell(winrt::Panel const& host);
    // Cells panel reports the lead cell's arranged slot to confine the chevron. leadWidth < 0: none.
    void OnCellsArrangedInternal(double leadLeft, double leadWidth, double height);
    double GetContentVerticalOffset() const { return m_contentVerticalOffset; }
    void RefreshDensity();
    void RefreshCells();

    // Releases control-owned cell tooltips (recycle-out).
    void ReleaseCellToolTips();
    void RefreshCellToolTips();
    // A live tooltip value change restamps the cell level when the cell's actionability flipped.
    void OnCellToolTipChangedInternal(const winrt::UIElement& cell);
    // Raises NameProperty changed on cell peers that already exist; creates none.
    void RaiseCellAutomationNamesChangedInternal();

    void RefreshColumnVisibility(const winrt::TableViewColumn& column, winrt::Visibility visibility);
    double MeasuredWidthForColumn(const winrt::TableViewColumn& column) const;
    void InvalidateCells();


private:
    void ResetCellAutomationNames();
    void UpdateCellPeerItems(winrt::IInspectable const& dataItem);
    bool HasCellAutomationPeers(winrt::IInspectable const& otherThanItem = nullptr) const;

    // Restamps the current level after rebuilds because new/recycled cells arrive as tab stops.
    void ApplyFocusLevelInternal();
    bool SetCellsTabStopInternal(bool isTabStop);

    bool IsGridLevelFocusInternal();

    // Temporarily removes cell content from the tab order for one Tab walk; see the definition.
    void SuppressCellContentTabStopsForTabWalkInternal();
    void RestoreCellContentTabStopsInternal();

    void OnRowGotFocus(winrt::DependencyObject const& focusedElement);
    // Routes an expansion-state transition to this row's automation peer, if a client is listening.
    void RaiseExpandCollapseStateChanged(winrt::ExpandCollapseState oldState, winrt::ExpandCollapseState newState);

    // True when focus is on the row itself, not cell content (which keeps its own arrow keys).
    bool IsRowItselfFocused();

    // Installs a generated display element as a cell's content, wiring the ContentPresenter Content
    // binding a template column needs. GenerateDisplayElement alone is not a complete cell.
    void AttachCellContent(const winrt::Grid& cellWrapper, const winrt::FrameworkElement& cellElement);

    void OnCellsHostContextRequested(winrt::ContextRequestedEventArgs const& args);
    void OnTemplateRootContextRequested(winrt::ContextRequestedEventArgs const& args);
    void OnRowContextRequested(winrt::ContextRequestedEventArgs const& args);
    void ProcessContextRequest(
        TableViewDetails::ContextMenuTarget const& target,
        winrt::ContextRequestedEventArgs const& args);
    std::optional<TableViewDetails::ContextMenuTarget> MakeRowContextMenuTarget();
    std::optional<TableViewDetails::ContextMenuTarget> ResolveContextMenuTarget(
        winrt::ContextRequestedEventArgs const& args);
    std::optional<TableViewDetails::ContextMenuTarget> ResolveContextMenuTarget(
        winrt::DependencyObject const& source);

    void OnDataContextChanged(
        const winrt::FrameworkElement& sender,
        const winrt::DataContextChangedEventArgs& args);

    void OnColumnsVectorChanged(
        const winrt::IObservableVector<winrt::TableViewColumn>& sender,
        const winrt::IVectorChangedEventArgs& args);

    // Detach from / attach to the owning TableView's Columns vector. Shared by
    // SetOwningTableViewInternal (owner add/clear) and RefreshColumnsSubscriptionInternal
    // (same owner, Columns replaced). AttachColumnsSubscription is a no-op when owner is null.
    void DetachColumnsSubscription();
    void AttachColumnsSubscription(winrt::TableView const& owner);

    // Routes IsEnabled changes into UpdateVisualState so the row's
    // Disabled VSM activates when consumers toggle row IsEnabled at runtime.
    void OnIsEnabledChanged(
        const winrt::Windows::Foundation::IInspectable& sender,
        const winrt::Microsoft::UI::Xaml::DependencyPropertyChangedEventArgs& args);

    void OnExpanderGutterPointerPressed(
        const winrt::IInspectable& sender,
        const winrt::PointerRoutedEventArgs& args);
    void OnExpanderGutterPointerReleased(
        const winrt::IInspectable& sender,
        const winrt::PointerRoutedEventArgs& args);
    void OnExpanderGutterPointerCanceled(
        const winrt::IInspectable& sender,
        const winrt::PointerRoutedEventArgs& args);
    void UpdateExpanderGutterClip();

    // Returns true when the rebuild reached the row-chrome refresh (grid lines and row background).
    bool RebuildCells(bool updateExistingCellPeerItems = true);
    bool RebuildCellsCore(bool updateExistingCellPeerItems);
    void ReleaseCellElements(const winrt::Panel& host);
    void ClearOwnedCellToolTips(const winrt::Panel& host);

    // Coalesces a burst of Columns-collection changes into a single cell rebuild on the next
    // dispatcher tick (each realized row observes Columns, so N bulk edits would otherwise cost N
    // full RebuildCells per row). Recycle / owner / DataContext paths still rebuild synchronously.
    void QueueRebuildCells();
    void InvalidateCellsCurrent();
    void UpdateVisualState(bool useTransitions);
    void RefreshCellVisualGeometry();
    double m_contentVerticalOffset{ 0.0 };
    struct CellVisualGeometry
    {
        winrt::Thickness focusMargin;
        winrt::Thickness padding;
        winrt::Thickness displayPadding;
    };
    std::optional<CellVisualGeometry> m_cellVisualGeometry;

    tracker_ref<winrt::Panel> m_cellsHost{ this };
    tracker_ref<winrt::Border> m_gridLineBorder{ this };
    tracker_ref<winrt::FrameworkElement> m_rowChrome{ this };
    // Chevron hit target, loaded (x:Load) the first time the row shows a tree row. Null for a row that never did, or if a
    // re-template drops the part (indent still applies).
    tracker_ref<winrt::FrameworkElement> m_rowExpanderGutter{ this };
    // The template's gutter part was looked up (and loaded) since the last template apply.
    bool m_rowExpanderGutterResolved{ false };
    // The hierarchy visual states were last set for a tree row; a flat row that never was one skips them.
    bool m_hierarchyStatesApplied{ false };
    bool m_isTreeRow{ false };
    // The item the hierarchy state was last stamped for (tree rows only): a change of state is announced to UI
    // Automation only for the same item, never for a recycled row moving to another one.
    tracker_ref<winrt::IInspectable> m_hierarchyStampedItem{ this };
    // Transparent cell wrapper fill, created on first use and shared by this row's cells.
    winrt::Brush m_cellWrapperBackground{ nullptr };
    winrt::UIElement::PointerPressed_revoker m_gutterPointerPressedRevoker{};
    winrt::UIElement::PointerReleased_revoker m_gutterPointerReleasedRevoker{};
    winrt::UIElement::PointerExited_revoker m_gutterPointerExitedRevoker{};
    winrt::UIElement::PointerCaptureLost_revoker m_gutterPointerCaptureLostRevoker{};
    // Chevron toggles on release-inside, like TableViewGroupHeader, by the pointer that pressed it.
    bool m_isGutterPressed{ false };
    uint32_t m_gutterPressPointerId{ 0 };
    // Lead cell's last arranged slot in the cells host (negative width: none yet / none visible).
    double m_leadCellLeft{ 0.0 };
    double m_leadCellWidth{ -1.0 };
    double m_cellsArrangedHeight{ 0.0 };
    // Distinguishes "not arranged yet" from "arranged with no visible cell" (both report width -1).
    bool m_cellsArranged{ false };
    // Use auto_revoke for self-event subscriptions instead of manual token cleanup.
    winrt::FrameworkElement::DataContextChanged_revoker m_dataContextChangedRevoker{};
    winrt::UIElement::ContextRequested_revoker m_cellsHostContextRequestedRevoker{};
    winrt::UIElement::ContextRequested_revoker m_templateRootContextRequestedRevoker{};
    winrt::UIElement::ContextRequested_revoker m_contextRequestedRevoker{};
    winrt::Control::IsEnabledChanged_revoker m_isEnabledChangedRevoker{};
    winrt::UIElement::GotFocus_revoker m_gotFocusRevoker{};
    winrt::FrameworkElement::Unloaded_revoker m_unloadedRevoker{};
    weak_ref<winrt::TableView> m_owningTableView{ nullptr };
    winrt::IObservableVector<winrt::TableViewColumn>::VectorChanged_revoker m_columnsVectorChangedRevoker{};
    weak_ref<winrt::IObservableVector<winrt::TableViewColumn>> m_observedColumns{};

    bool m_isPointerOver{ false };
    bool m_isPressed{ false };
    bool m_suppressTrailingGridLine{ false };
    bool m_suppressBottomGridLine{ false };

    // Selection commits on pointer-release (ListViewBaseItem parity), so a pan or a cancelled
    // press does not select the row it started on. The id pins it to the arming pointer.
    bool m_selectOnPointerRelease{ false };
    uint32_t m_selectPointerId{ 0 };

    // False = row-level focus; true = cell-level focus. Recycled rows return at row level.
    bool m_isCellLevel{ false };
    winrt::FrameworkElement::Loaded_revoker m_loadedRevoker{};

    // originalLocalValue: raw local value (UnsetValue, boxed bool, or BindingExpression).
    struct SuppressedContentTabStop
    {
        winrt::weak_ref<winrt::UIElement> element{ nullptr };
        winrt::IInspectable originalLocalValue{ nullptr };
    };

    std::vector<SuppressedContentTabStop> m_suppressedContentTabStops{};

    // Prevent DataContextChanged re-entry while RebuildCells updates child DCs.
    bool m_isRebuildingCells{ false };
    bool m_densityRefreshPending{ false };

    bool m_rebuildCellsQueued{ false };
    double m_cellFontSize{ 0.0 };

    // One-shot: set by the DataContext rebuild, consumed by the next ElementPrepared, cleared by any other rebuild.
    bool m_cellsRebuiltForDataContext{ false };
    // Cells were cleared or a rebuild was dropped/queued while the DataContext rebuild ran.
    bool m_cellsInvalidated{ false };
    // Between ElementClearing (SetOwningTableViewInternal without rebuild) and the next prepare.
    bool m_inRecyclePool{ false };
    winrt::weak_ref<winrt::AutomationPeer> m_itemAutomationPeer{ nullptr };

};
