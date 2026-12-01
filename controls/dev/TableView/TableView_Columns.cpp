// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TableView.h"
#include "TableViewColumn.h"
#include "TableViewColumnHeader.h"
#include "TableViewRow.h"
#include "TableViewCellsPanel.h"
#include "TableViewToolTipHelpers.h"
#include "TVDiag.h"

#include <algorithm>

// Column DP wiring, per-column updates, and frozen-column layout live here.
// The column-width layout engine (Pixel/Auto/Star resolution) lives in TableView_Layout.cpp.

namespace
{
    bool TrySetColumnOwnerForTracking(winrt::TableView const& owner, winrt::TableViewColumn const& column)
    {
        if (!column)
        {
            return false;
        }

        if (winrt::get_self<TableViewColumn>(column)->SetOwningTableViewInternal(owner))
        {
            return true;
        }

        TVDiag::LogRetailF(L"[TableView] A column already owned by another TableView was ignored.");
        return false;
    }
}

// Leading-frozen columns must be a contiguous prefix so the pinned band aligns.
double TableView::ComputeLeadingFrozenWidth()
{
    double width = 0.0;
    if (auto columns = Columns())
    {
        // Only a contiguous leading prefix (from column 0) is frozen. A Leading flag on a
        // non-prefix column is ignored so it cannot corrupt the pinned-band layout.
        TableViewDetails::ForEachLeadingFrozenColumn(*this, columns, [&width](auto const& column)
            {
                width += column.Visibility() == winrt::Visibility::Visible ? std::max(0.0, column.ActualWidth()) : 0.0;
            });
    }
    return width;
}

void TableView::RefreshFrozenColumns()
{
    const double leadingFrozenWidth = ComputeLeadingFrozenWidth();
    double horizontalOffset = 0.0;
    if (auto bodyScroller = m_bodyScroller.get())
    {
        horizontalOffset = bodyScroller.HorizontalOffset();
    }

    // A live reorder drag owns the header cells until a layout change cancels it.
    const bool reorderOwnsHeaders = m_columnReorder && m_columnReorder->dragging && !m_columnReorder->stale;
    if (reorderOwnsHeaders && ColumnReorderLayoutChanged(leadingFrozenWidth, horizontalOffset))
    {
        QueueCancelColumnReorderDrag();
    }

    // No active frozen columns; avoid walking realized rows on every scroll.
    if (leadingFrozenWidth <= 0.0 && !m_frozenColumnsActive)
    {
        return;
    }

    // Run once after deactivation to clear prior transforms and clips.
    m_frozenColumnsActive = leadingFrozenWidth > 0.0;

    // Header and row cells share pinning so they stay aligned.
    if (auto headerHost = m_headerHost.get(); headerHost && !(m_columnReorder && m_columnReorder->dragging && !m_columnReorder->stale))
    {
        TableViewCellsPanel::ApplyFrozenColumnLayout(headerHost, horizontalOffset, leadingFrozenWidth);
    }

    // Re-pin realized rows.
    ForEachRealizedRow([&](winrt::TableViewRow const& row)
    {
        winrt::get_self<TableViewRow>(row)->RefreshFrozenColumnLayout(horizontalOffset, leadingFrozenWidth);
    });
}

void TableView::PinFrozenColumnsForRow(const winrt::TableViewRow& row)
{
    if (!row)
    {
        return;
    }

    const double leadingFrozenWidth = ComputeLeadingFrozenWidth();
    if (leadingFrozenWidth <= 0.0)
    {
        return;
    }

    double horizontalOffset = 0.0;
    if (auto bodyScroller = m_bodyScroller.get())
    {
        horizontalOffset = bodyScroller.HorizontalOffset();
    }

    // The row owns its cell panel; ask it to pin its own cells (the same path RefreshFrozenColumns
    // uses) instead of having TableView reach into and lay out the row's panel.
    winrt::get_self<TableViewRow>(row)->RefreshFrozenColumnLayout(horizontalOffset, leadingFrozenWidth);
}

void TableView::DetachAllColumnOwners()
{
    bool purgedSortState = false;
    for (auto const& weakCol : m_trackedColumns)
    {
        if (auto col = weakCol.get())
        {
            winrt::get_self<TableViewColumn>(col)->SetOwningTableViewInternal(nullptr);
            purgedSortState |= PurgeColumnFromSortState(col);
        }
    }
    m_trackedColumns.clear();
    CancelPendingSortRestore();

    if (purgedSortState)
    {
        QueueClearSortAfterColumnRemoval();
    }
}

void TableView::TrackColumnsFromVector(winrt::IObservableVector<winrt::TableViewColumn> const& columns)
{
    if (!columns)
    {
        return;
    }

    const uint32_t size = columns.Size();
    m_trackedColumns.reserve(size);
    for (uint32_t i = 0; i < size; ++i)
    {
        auto col = columns.GetAt(i);
        const bool ownsColumn = TrySetColumnOwnerForTracking(*this, col);
        m_trackedColumns.push_back(tracker_ref<winrt::TableViewColumn>{ this, ownsColumn ? col : nullptr });
    }
}

void TableView::OnColumnsPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    // Avoid rehooking the same vector.
    if (args.OldValue() == args.NewValue())
    {
        return;
    }

    CancelColumnReorderDrag();
    ExpireLockedColumnHolds();

    // Detach the old vector so replaced Columns do not leak subscriptions or owners.
    if (m_columnsVectorChangedToken.value)
    {
        if (auto oldColumns = args.OldValue().try_as<winrt::IObservableVector<winrt::TableViewColumn>>())
        {
            oldColumns.VectorChanged(m_columnsVectorChangedToken);
        }
        m_columnsVectorChangedToken = {};
    }

    // Re-hook observable vectors; Columns is ABI-projected as IVector<>.
    if (auto newColumns = args.NewValue().try_as<winrt::IObservableVector<winrt::TableViewColumn>>())
    {
        auto weakThis = get_weak();
        m_columnsVectorChangedToken = newColumns.VectorChanged(
            [weakThis](winrt::IObservableVector<winrt::TableViewColumn> const& sender, winrt::IVectorChangedEventArgs const& args)
            {
                if (auto strongThis = weakThis.get(); strongThis && !strongThis->IsUnreachable())
                {
                    strongThis->OnColumnsVectorChanged(sender, args);
                }
            });
    }

    // Treat replacement as a reset so ownership and headers match the new vector.
    if (auto newColumns = args.NewValue().try_as<winrt::IObservableVector<winrt::TableViewColumn>>())
    {
        // Inline Reset semantics because IVectorChangedEventArgs cannot be synthesized here.
        DetachAllColumnOwners();
        TrackColumnsFromVector(newColumns);
        ScheduleReattachedColumnCellRegenerations();
        RebuildHeaders();
        // Columns replaced: recompute Auto widths for the new set and re-pin frozen columns.
        ResetColumnDesiredWidths();
        // Realized rows keep old revokers when the owner is unchanged; re-subscribe them.
        ForEachRealizedRow([](winrt::TableViewRow const& row)
        {
            winrt::get_self<TableViewRow>(row)->RefreshColumnsSubscriptionInternal();
        });
    }
    else
    {
        // Non-observable value: drop column tracking.
        DetachAllColumnOwners();
        RebuildHeaders();
        // Flush realized rows' prior revokers; no non-observable vector is attached.
        ForEachRealizedRow([](winrt::TableViewRow const& row)
        {
            winrt::get_self<TableViewRow>(row)->RefreshColumnsSubscriptionInternal();
        });
    }

    // Replacing the whole vector raises no VectorChanged, so announce the shape change here.
    QueueRaiseColumnsStructureChanged();
}

void TableView::OnColumnsVectorChanged(
    const winrt::IObservableVector<winrt::TableViewColumn>& sender,
    const winrt::IVectorChangedEventArgs& args)
{
    CancelColumnReorderDrag();

    // Track columns incrementally so owner back-pointers stay in sync without diffing.
    const auto change = args.CollectionChange();
    const auto index = args.Index();

    // Only the moving column's own remove and insert skip hold expiry and header release.
    auto const moving = m_movingColumn.get();
    const bool movingChange = moving &&
        ((change == winrt::CollectionChange::ItemRemoved && index < m_trackedColumns.size() && m_trackedColumns[index].get() == moving) ||
         (change == winrt::CollectionChange::ItemInserted && index < sender.Size() && sender.GetAt(index) == moving));
    if (!movingChange)
    {
        ExpireLockedColumnHolds();
    }

    winrt::TableViewColumn reattached{ nullptr };
    switch (change)
    {
    case winrt::CollectionChange::ItemInserted:
    {
        if (index < sender.Size())
        {
            auto col = sender.GetAt(index);
            bool ownsColumn = false;
            if (col)
            {
                auto colImpl = winrt::get_self<TableViewColumn>(col);
                ownsColumn = colImpl->SetOwningTableViewInternal(*this);
                if (ownsColumn)
                {
                    // Clear a stale grow-only accumulator; a user reorder keeps the width already grown to.
                    if (!movingChange)
                    {
                        colImpl->ResetDesiredWidthInternal();
                    }
                    RestoreSortOfMovedColumn(col);
                    reattached = col;
                }
                else
                {
                    TVDiag::LogRetailF(L"[TableView] A column already owned by another TableView was ignored.");
                }
            }
            m_trackedColumns.insert(
                m_trackedColumns.begin() + std::min<size_t>(index, m_trackedColumns.size()),
                tracker_ref<winrt::TableViewColumn>{ this, ownsColumn ? col : nullptr });
        }
        break;
    }
    case winrt::CollectionChange::ItemRemoved:
    {
        if (index < m_trackedColumns.size())
        {
            if (auto col = m_trackedColumns[index].get())
            {
                winrt::get_self<TableViewColumn>(col)->SetOwningTableViewInternal(nullptr);
                // A column that has left Columns must not stay the active sort. Reshaping here
                // would run inside the VectorChanged callback, so the clear is deferred until the
                // collection has settled.
                PurgeLeavingColumnFromSortState(col);
            }
            m_trackedColumns.erase(m_trackedColumns.begin() + index);
        }
        break;
    }
    case winrt::CollectionChange::ItemChanged:
    {
        if (index < m_trackedColumns.size())
        {
            auto oldCol = m_trackedColumns[index].get();
            if (oldCol)
            {
                winrt::get_self<TableViewColumn>(oldCol)->SetOwningTableViewInternal(nullptr);
                PurgeLeavingColumnFromSortState(oldCol);
            }
            if (index < sender.Size())
            {
                auto newCol = sender.GetAt(index);
                bool ownsColumn = false;
                if (newCol)
                {
                    auto newColImpl = winrt::get_self<TableViewColumn>(newCol);
                    ownsColumn = newColImpl->SetOwningTableViewInternal(*this);
                    if (ownsColumn)
                    {
                        // Clear any stale grow-only accumulator the incoming instance carried from
                        // elsewhere, but preserve it when the SAME instance is re-notified in place (a
                        // no-op change must not drop the column's accumulated Auto max).
                        if (newCol != oldCol)
                        {
                            newColImpl->ResetDesiredWidthInternal();
                        }
                        RestoreSortOfMovedColumn(newCol);
                        reattached = newCol;
                    }
                    else
                    {
                        TVDiag::LogRetailF(L"[TableView] A column already owned by another TableView was ignored.");
                    }
                }
                m_trackedColumns[index] = tracker_ref<winrt::TableViewColumn>{ this, ownsColumn ? newCol : nullptr };
            }
        }
        break;
    }
    case winrt::CollectionChange::Reset:
    default:
    {
        // Reset owner back-pointers against the current vector contents.
        DetachAllColumnOwners();
        TrackColumnsFromVector(sender);
        break;
    }
    }

    if (change == winrt::CollectionChange::Reset)
    {
        ScheduleReattachedColumnCellRegenerations();
    }
    else
    {
        ScheduleReattachedColumnCellRegeneration(reattached);
    }

    QueueRebuildHeaders();

    // QueueRebuildHeaders updates visuals only; UIA clients must be told the grid shape changed.
    QueueRaiseColumnsStructureChanged();

    // Realized rows observe Columns directly; no TableView broadcast is needed.
    if (change == winrt::CollectionChange::Reset)
    {
        // The whole vector was replaced: clear every grow-only accumulator and re-resolve.
        ResetColumnDesiredWidths();
    }
    else
    {
        // An incremental add / remove / change does not alter the row data, so pre-existing columns
        // keep their accumulated Auto max (resetting them would shrink unrelated columns to only the
        // currently realized rows). A newly inserted column starts fresh at 0 and grows from content;
        // re-resolve to pick up the new fixed total and star share.
        InvalidateMeasure();
    }

    // Release detached columns' headers last, as it runs app code; the moving column comes straight back.
    if (change != winrt::CollectionChange::ItemInserted && !movingChange)
    {
        ReleaseHeaderCells(m_headerHost.get(), HeaderRelease::DetachedColumns);
    }
}

void TableView::OnColumnVisibilityChanged(const winrt::TableViewColumn& column)
{
    CancelColumnReorderDrag();
    if (!column)
    {
        return;
    }

    const auto visibility = column.Visibility();

    if (auto headerHost = m_headerHost.get())
    {
        if (auto headerCell = TableViewCellsPanel::CellForColumn(headerHost, column))
        {
            // Read before collapsing: a collapsed cell drops focus, leaving it nowhere.
            const int32_t focusIndex = visibility == winrt::Visibility::Collapsed
                ? GetCollapsingHeaderFocusIndex(headerHost, headerCell)
                : -1;

            headerCell.Visibility(visibility);

            if (focusIndex >= 0 && FocusVisibleHeaderFrom(focusIndex, +1) < 0 && FocusVisibleHeaderFrom(focusIndex - 1, -1) < 0)
            {
                FocusBodyEntryTarget(false /* select */);
            }
        }
    }

    // The row owns its cells; ask each to apply the column's visibility instead of reaching
    // through the row into its cell panel and mutating each cell here.
    ForEachRealizedRow([&](winrt::TableViewRow const& row)
    {
        winrt::get_self<TableViewRow>(row)->RefreshColumnVisibility(column, visibility);
    });

    // Visibility can move the terminal column. Evaluate after layout so Auto and Star widths,
    // transforms, and the body viewport are final.
    QueueTerminalGridLineRefresh();

    // Keep a synchronous RefreshFrozenColumns here: collapsing a column changes the leading
    // frozen-band width without changing any surviving column's ActualWidth, so ResolveColumnWidths'
    // `changed` gate stays false and would never re-pin. Refresh it directly.
    InvalidateMeasure();
    RefreshFrozenColumns();
    RefreshResizeGripperAvailability();
    // Whether a header can be reordered depends on the visibility of the others.
    if (CanUserReorderColumns())
    {
        RefreshHeaderTabStopsInternal();
    }

    // UIA addresses only visible columns (IsVisibleColumn), so a visibility flip shifts column
    // indices just like an add/remove.
    QueueRaiseColumnsStructureChanged();
}

// The column is already Collapsed here, so its own cell is not counted: the result is the index the
// next visible header takes.
int32_t TableView::GetCollapsingHeaderFocusIndex(const winrt::Panel& host, const winrt::FrameworkElement& headerCell) const
{
    auto const root = XamlRoot();
    if (!host || !headerCell || !root)
    {
        return -1;
    }

    auto current = winrt::FocusManager::GetFocusedElement(root).try_as<winrt::DependencyObject>();
    while (current && current != headerCell)
    {
        current = winrt::VisualTreeHelper::GetParent(current);
    }
    if (!current)
    {
        return -1;
    }

    int32_t index = 0;
    for (auto const& child : host.Children())
    {
        if (child == headerCell)
        {
            return index;
        }
        if (auto const element = child.try_as<winrt::FrameworkElement>())
        {
            if (auto const childColumn = element.Tag().try_as<winrt::TableViewColumn>();
                childColumn && childColumn.Visibility() == winrt::Visibility::Visible)
            {
                ++index;
            }
        }
    }
    return -1;
}

void TableView::OnColumnWidthChanged(const winrt::TableViewColumn& column)
{
    if (!column)
    {
        return;
    }

    // A Width-mode, MinWidth, or MaxWidth change alters the fixed total and star factors, but none of
    // them is a data-set change, so do NOT reset the grow-only Auto accumulator (that would let an
    // Auto column shrink to only the currently realized rows). Re-resolve on the next measure pass.
    //
    // For a Pixel column, TableViewColumn::OnPropertyChanged already wrote the final ActualWidth (via
    // UpdateActualWidth) BEFORE this runs, so ResolveColumnWidths computes an unchanged width
    // (changed == false) and skips BOTH its cell-panel re-arrange and its frozen re-pin. Compensate
    // directly: re-arrange the header + row cell panels at the new width and re-pin frozen columns.
    // (For Auto/Star the deferred resolve also does both on the real width; these direct calls are
    // idempotent there.)
    InvalidateMeasure();
    InvalidateCellPanels();
    RefreshFrozenColumns();
    QueueTerminalGridLineRefresh();

    // A drag converts columns to Pixel as it goes; re-evaluating then would pull the gripper out
    // from under the pointer. DragCompleted refreshes instead.
    if (!m_activeColumnResizeDrag)
    {
        RefreshResizeGripperAvailability();
    }
}

void TableView::OnColumnCellTemplateChanged(const winrt::TableViewColumn& column, bool resetAutoWidth)
{
    if (!column)
    {
        return;
    }

    EndEditOfChangedColumn(column);
    ScheduleColumnCellRegeneration(column, resetAutoWidth);
}

void TableView::ScheduleColumnCellRegeneration(const winrt::TableViewColumn& column, bool resetAutoWidth, bool postOffTree)
{
    auto* const columnImpl = winrt::get_self<TableViewColumn>(column);

    // Regenerating cells inside measure or arrange would mutate the tree being laid out. Layout can
    // measure a dirty cell without passing through any of this control's overrides, so once the
    // table is in a live tree the regeneration is always posted. At most one post per column; the
    // reset requests are OR'ed into it.
    if (postOffTree || XamlRoot() || IsLoaded())
    {
        if (columnImpl->QueueCellContentChangeInternal(resetAutoWidth))
        {
            return;
        }
        const uint32_t generation = columnImpl->CellContentChangeGenerationInternal();
        auto const queue = DispatcherQueue();
        const bool posted = queue && queue.TryEnqueue([weakColumn = winrt::make_weak(column), generation]()
            {
                auto const liveColumn = weakColumn.get();
                if (!liveColumn)
                {
                    return;
                }
                auto* const liveColumnImpl = winrt::get_self<TableViewColumn>(liveColumn);
                if (liveColumnImpl->CellContentChangeGenerationInternal() != generation)
                {
                    return;
                }
                // The column may have moved to another table meanwhile; its current owner regenerates.
                if (auto const owner = liveColumnImpl->GetOwningTableView())
                {
                    winrt::get_self<TableView>(owner)->RegenerateColumnCellsFromPost(liveColumn);
                }
                else
                {
                    // The owner went away without releasing the column; keep the change pending for
                    // the next owner, which can post again.
                    liveColumnImpl->InvalidateCellContentChangePostInternal();
                }
            });
        // Without a post (teardown) the change stays pending for the next regeneration.
        columnImpl->SetCellContentChangePostedInternal(posted);
        return;
    }

    RegenerateColumnCells(column, resetAutoWidth);
}

// A change still pending when a column left never reached the cells its rows kept, also those of an
// unloaded table. It is not new content: an edit open now was generated after it, so it is
// rescheduled, and holds for that edit, rather than ending it. It runs app code, so it is posted even
// off a live tree, after the Columns change is tracked; it is queued before the rows' own rebuild,
// which then restamps the regenerated cells.
void TableView::ScheduleReattachedColumnCellRegeneration(const winrt::TableViewColumn& column)
{
    auto* const columnImpl = column ? winrt::get_self<TableViewColumn>(column) : nullptr;
    if (!columnImpl || !columnImpl->HasPendingCellContentChangeInternal())
    {
        return;
    }
    if (auto const owner = columnImpl->GetOwningTableView(); owner && winrt::get_self<TableView>(owner) == this)
    {
        ScheduleColumnCellRegeneration(column, false /* resetAutoWidth */, true /* postOffTree */);
    }
}

void TableView::ScheduleReattachedColumnCellRegenerations()
{
    for (auto const& tracked : m_trackedColumns)
    {
        ScheduleReattachedColumnCellRegeneration(tracked.get());
    }
}

// The open editor writes through the content being replaced, so a change to the edited column ends
// its edit at once, as the synchronous row rebuild did (TableViewRow::RebuildCellsCore, hence the
// layout-pass close). A change from a BeginningEdit handler comes before the editor is generated,
// so the edit opens from the new content; a later one abandons the opening edit.
void TableView::EndEditOfChangedColumn(const winrt::TableViewColumn& column)
{
    if (!column || !IsEditing() || m_currentEditColumn.get() != column)
    {
        return;
    }
    if (m_editState == EditState::Beginning)
    {
        if (m_pendingBeginEditGeneratingEditor)
        {
            m_abandonPendingBeginEdit = true;
        }
        return;
    }
    // App code run by the close in progress (a CellEditEnding handler, a setter, ConvertBack, a
    // PropertyChanged handler) made the change: that close ends the edit with its own action, and
    // the regeneration waits for it.
    if (m_editState == EditState::Ending || m_editValueTransferDepth > 0)
    {
        return;
    }
    TerminateEditWithoutVisualRestore(true /* insideLayoutPass */);
}

void TableView::RegenerateColumnCells(const winrt::TableViewColumn& column, bool resetAutoWidth)
{
    auto* const columnImpl = winrt::get_self<TableViewColumn>(column);

    // Regenerating would force the open edit closed. A change to the edited column ended its edit
    // unless a close was already in progress, so any edit open now began after the change, is a Tab
    // move, or is still closing: keep the change pending until it closes.
    if (IsEditing() || m_tabEditMovePending)
    {
        columnImpl->QueueCellContentChangeInternal(resetAutoWidth);
        HoldCellRegenerationUntilEditCloses(column);
        return;
    }

    // This regeneration also applies a change still pending from an earlier request.
    resetAutoWidth = columnImpl->TakeQueuedCellContentChangeInternal() || resetAutoWidth;

    // Rebuild realized rows so the new CellTemplate is applied; virtualized rows pick it up on realization.
    // GenerateElementCore is app code: a throw from one row does not skip the others.
    std::exception_ptr failure;
    ForEachRealizedRow([&failure](winrt::TableViewRow const& row)
    {
        try
        {
            winrt::get_self<TableViewRow>(row)->RefreshCells();
        }
        catch (...)
        {
            if (!failure)
            {
                failure = std::current_exception();
            }
        }
    });

    // The new template can be narrower or wider than the old cells: recompute only THIS column's Auto
    // content width. Reset only this column's grow-only accumulator -- a global reset would shrink
    // unrelated Auto columns to only the currently-realized rows (the same reason OnColumnsVectorChanged
    // does not reset pre-existing columns).
    if (resetAutoWidth)
    {
        columnImpl->ResetDesiredWidthInternal();
    }
    InvalidateMeasure();
    RefreshCellFocusLevelsInternal();

    if (failure)
    {
        // The change has not reached every cell, so it stays pending for the next regeneration.
        columnImpl->QueueCellContentChangeInternal(resetAutoWidth);
        std::rethrow_exception(failure);
    }
}

// Posted regenerations run app code (GenerateElementCore) with no caller to receive a throw, so,
// like TableViewRow::QueueRebuildCells, they never let one escape to the dispatcher.
void TableView::RegenerateColumnCellsFromPost(const winrt::TableViewColumn& column)
{
    try
    {
        RegenerateColumnCells(column, false /* resetAutoWidth */);
    }
    catch (...)
    {
        TVDiag::LogRetailF(L"[TableView] A posted cell regeneration failed (HRESULT 0x%08X).",
            static_cast<unsigned int>(winrt::to_hresult()));
    }
}

void TableView::HoldCellRegenerationUntilEditCloses(const winrt::TableViewColumn& column)
{
    winrt::get_self<TableViewColumn>(column)->InvalidateCellContentChangePostInternal();
    auto const known = std::find_if(m_cellRegenerationsAfterEdit.begin(), m_cellRegenerationsAfterEdit.end(),
        [&column](auto const& weakColumn) { return weakColumn.get() == column; });
    if (known == m_cellRegenerationsAfterEdit.end())
    {
        m_cellRegenerationsAfterEdit.push_back(winrt::make_weak(column));
    }
}

void TableView::ReleaseCellRegenerationsAfterEdit()
{
    if (m_cellRegenerationsAfterEdit.empty() || IsEditing() || m_tabEditMovePending)
    {
        return;
    }

    // Edit close can run inside a layout pass, so the regeneration is posted.
    auto const queue = DispatcherQueue();
    if (!queue)
    {
        return;
    }
    queue.TryEnqueue([weakThis = get_weak(), columns = std::exchange(m_cellRegenerationsAfterEdit, {})]()
        {
            auto const strongThis = weakThis.get();
            if (!strongThis)
            {
                return;
            }
            auto const table = strongThis.as<winrt::TableView>();
            for (auto const& weakColumn : columns)
            {
                auto const column = weakColumn.get();
                auto* const columnImpl = column ? winrt::get_self<TableViewColumn>(column) : nullptr;
                // A column that moved on is regenerated by its new owner. A newer change's own post
                // handles it; holding here would invalidate that post.
                if (!columnImpl || !columnImpl->HasPendingCellContentChangeInternal() ||
                    columnImpl->IsCellContentChangePostedInternal() ||
                    columnImpl->GetOwningTableView() != table)
                {
                    continue;
                }
                // An edit opened since was generated from the current content: the change waits for
                // it rather than ending it.
                if (strongThis->IsEditing() || strongThis->m_tabEditMovePending)
                {
                    strongThis->HoldCellRegenerationUntilEditCloses(column);
                }
                else
                {
                    strongThis->RegenerateColumnCellsFromPost(column);
                }
            }
        });
}

void TableView::OnColumnHeaderChanged(const winrt::TableViewColumn& column)
{
    // Header content changed: re-render headers, then recompute only the CHANGED column's Auto width
    // (a changed header can be wider or narrower than that column's cells). Reset only this column's
    // grow-only accumulator -- a global reset would shrink UNRELATED Auto columns to only the
    // currently-realized rows. Resetting even when the column is currently Pixel/Star preserves the
    // "switched back to Auto" stale-width safeguard for that one column.
    // An old UIElement Header is the app's again now, as with ContentControl.Content, not after the
    // rebuild. Any other content stays until the rebuild, so the header does not go blank meanwhile.
    auto const headerHost = m_headerHost.get();
    if (auto const headerCell = TableViewCellsPanel::CellForColumn(headerHost, column).try_as<winrt::TableViewColumnHeader>())
    {
        if (headerCell.Content().try_as<winrt::UIElement>()
            && !winrt::get_self<TableViewColumnHeader>(headerCell)->OwnsContentInternal())
        {
            ReleaseHeaderCells(headerHost, HeaderRelease::Column, column);
        }
    }
    QueueRebuildHeaders();
    if (column)
    {
        winrt::get_self<TableViewColumn>(column)->ResetDesiredWidthInternal();
    }
    InvalidateMeasure();
}

void TableView::OnColumnHeaderToolTipChanged(const winrt::TableViewColumn& column)
{
    if (!column)
    {
        return;
    }

    // Only the realized header carries a tooltip; RebuildHeaders reads the current value when it runs.
    auto const host = m_headerHost.get();
    if (!host)
    {
        return;
    }

    if (auto const headerCell = TableViewCellsPanel::CellForColumn(host, column))
    {
        TableViewDetails::ApplyHeaderToolTip(headerCell, column.HeaderToolTip());
    }
    RefreshHeaderTabStopsInternal();
}

void TableView::OnColumnFrozenEdgeChanged(const winrt::TableViewColumn& column)
{
    CancelColumnReorderDrag();
    if (!column)
    {
        return;
    }

    // Re-render headers to re-tag cells for the new frozen prefix; RebuildHeaders ends with
    // RefreshFrozenColumns, which re-pins the leading-frozen band on the header and realized rows.
    QueueRebuildHeaders();
}
