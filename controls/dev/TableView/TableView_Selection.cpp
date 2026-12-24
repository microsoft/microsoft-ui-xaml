// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TableView.h"
#include "TableViewRow.h"
#include "TableViewGroupInfo.h"
#include "GroupedEntry.h"
#include "TVDiag.h"

#include <utility>
#include <vector>

// Row selection: single-item, row-scoped.
//
// SelectionModel owns the selected index and reconciles it across collection changes - the same
// component ItemsView uses. This file is the layer around it: the DP projections, the row chrome,
// the gestures and the automation events. SelectedItem and SelectedIndex are read-only to apps,
// so this control is their only writer.

namespace
{
    // Restores the previous value rather than clearing, so nesting cannot unlatch an outer scope.
    struct ScopedFlag
    {
        ScopedFlag(bool& flag, bool value) noexcept : m_flag(flag), m_previous(flag) { m_flag = value; }
        ~ScopedFlag() { m_flag = m_previous; }

        ScopedFlag(ScopedFlag const&) = delete;
        ScopedFlag& operator=(ScopedFlag const&) = delete;

    private:
        bool& m_flag;
        bool m_previous;
    };

    bool IsResolvableSelectionAnnouncementRow(
        winrt::TableView const& owner,
        winrt::TableViewRow const& row,
        winrt::AutomationPeer const& peer,
        winrt::IInspectable const& expectedItem)
    {
        if (!owner || !row || !peer || !expectedItem ||
            winrt::get_self<TableViewRow>(row)->GetOwningTableView() != owner)
        {
            return false;
        }

        auto const repeater = winrt::get_self<TableView>(owner)->GetRowsRepeaterInternal();
        if (!repeater)
        {
            return false;
        }

        const int32_t index = repeater.GetElementIndex(row);
        auto const element = index >= 0 ? repeater.TryGetElement(index).try_as<winrt::TableViewRow>() : nullptr;
        // Identity, not just index: a recycled container can still report an index while it has
        // already been re-bound to a different item, so either announcement - selected or removed
        // from selection - would name the wrong record.
        auto const actualItem = winrt::get_self<TableView>(owner)->UnwrapDataItem(row.DataContext());
        return element == row && actualItem && TableView::SameInspectableIdentity(actualItem, expectedItem);
    }
}

bool TableView::CanSelectRows()
{
    return SelectionMode() != winrt::TableViewSelectionMode::None;
}

bool TableView::HasRowsSource() const
{
    if (auto const repeater = m_rowsRepeater.get())
    {
        return repeater.ItemsSourceView() != nullptr;
    }

    return false;
}

// ----- SelectionModel plumbing -----

template <typename Call>
void TableView::CallSelectionModel(Call&& call)
{
    m_selectionModelAppFault = {};
    ++m_selectionModelCallDepth;
    auto const depth = wil::scope_exit([this]() noexcept { --m_selectionModelCallDepth; });
    try
    {
        std::forward<Call>(call)();
        // A hop whose exception SelectionModel swallowed must not keep the app's error object alive.
        m_selectionModelAppFault = {};
    }
    catch (...)
    {
        TableViewTip::RestoreAppFault(std::exchange(m_selectionModelAppFault, {}));
        throw;
    }
}

void TableView::EnsureSelectionModel()
{
    if (m_selectionModel)
    {
        return;
    }

    m_selectionModel.set(winrt::SelectionModel{});
    m_selectionModel.get().SingleSelect(true);

    auto weakThis = get_weak();
    m_selectionModelChangedRevoker = m_selectionModel.get().SelectionChanged(
        winrt::auto_revoke,
        [weakThis](winrt::SelectionModel const& sender, winrt::SelectionModelSelectionChangedEventArgs const& args)
        {
            if (auto strongThis = weakThis.get(); strongThis && !strongThis->IsReleased())
            {
                strongThis->OnSelectionModelSelectionChanged(sender, args);
            }
        });
}

void TableView::UpdateSelectionModelSource()
{
    if (!m_selectionModel)
    {
        return;
    }

    winrt::IInspectable rowsSource{ nullptr };
    if (auto const repeater = m_rowsRepeater.get())
    {
        // The repeater's view, not the raw source: SelectionNode reuses an ItemsSourceView it is
        // handed, so the model and the repeater observe one shared view in one subscription order
        // instead of racing two independent views over the same collection.
        rowsSource = repeater.ItemsSourceView();
    }

    // Source has no identity short-circuit: assigning the same source again clears the selection.
    if (m_selectionModel.get().Source() != rowsSource)
    {
        CallSelectionModel([&]() { m_selectionModel.get().Source(rowsSource); });
    }
}

int32_t TableView::SelectedIndexInternal() const
{
    if (m_selectionModel)
    {
        // Flat source, so the path is one deep when there is a selection.
        if (auto const path = m_selectionModel.get().SelectedIndex(); path && path.GetSize() > 0)
        {
            return path.GetAt(0);
        }
    }

    return -1;
}

winrt::IInspectable TableView::SelectedItemInternal() const
{
    return SelectedItemForIndex(SelectedIndexInternal());
}

winrt::IInspectable TableView::SelectedItemForIndex(int32_t index) const
{
    // SelectionModel::SelectedItem indexes its source without a bounds check, and the model can be
    // momentarily ahead of or behind the collection while a change is being dispatched.
    if (!m_selectionModel || index < 0 || index >= GetItemsSourceCount())
    {
        return nullptr;
    }

    return m_selectionModel.get().SelectedItem();
}

// ----- Deferred reload request -----
//
// Only one thing defers now: unload drains the repeater's source, and re-sourcing on load hands
// SelectionModel a new view, which clears it. The selected item is held across that round trip.
// ItemsView needs no equivalent because it never drains its repeater on unload.

bool TableView::ShouldDeferSelectionRequest()
{
    return !CanSelectRows() || !HasRowsSource();
}

void TableView::ClearPendingSelection()
{
    m_pendingSelectedItem.set(nullptr);
    m_pendingSelectedIdentity.clear();
}

winrt::hstring TableView::HierarchyIdentityForIndex(int32_t index) const
{
    if (index < 0 || !m_tableViewSourceRowMetadata || !m_tableViewSourceRowMetadata->IsHierarchicalSource())
    {
        return {};
    }

    try
    {
        return m_tableViewSourceRowMetadata->GetIdentity(index);
    }
    catch (...)
    {
        // Mid-reshape the row may not be addressable; the object anchor still applies.
        return {};
    }
}

bool TableView::DrainPendingSelection()
{
    if (ShouldDeferSelectionRequest())
    {
        return false;
    }

    if (auto const pendingItem = m_pendingSelectedItem.get())
    {
        auto const pendingIdentity = m_pendingSelectedIdentity;
        ClearPendingSelection();

        // The selected object first: keys are re-read on a Refresh, so the key the row had may now name another item.
        // A tree falls back to the node key, for an object the app replaced with one of the same key.
        int32_t index = IndexOfItem(pendingItem);
        if (index < 0 && !pendingIdentity.empty() && m_tableViewSourceRowMetadata &&
            m_tableViewSourceRowMetadata->IsHierarchicalSource())
        {
            int32_t candidate = -1;
            TableViewRowInfo info{};
            if (m_tableViewSourceRowMetadata->TryGetIndexForIdentity(pendingIdentity, candidate) &&
                TryGetRowInfo(candidate, info) && info.Kind == TableViewRowKind::Data)
            {
                index = candidate;
            }
        }

        ApplySelection(index);
        return true;
    }

    return false;
}

int32_t TableView::IndexOfItem(winrt::IInspectable const& item) const
{
    if (!item)
    {
        return -1;
    }

    auto const repeater = m_rowsRepeater.get();
    if (!repeater)
    {
        return -1;
    }

    auto const view = repeater.ItemsSourceView();
    if (!view)
    {
        return -1;
    }

    // SelectionModel indexes but does not look items up, so resolving a held item on reload still
    // needs this. Linear scan: it runs at most once per reload.
    auto const target = UnwrapDataItem(item);
    const bool isValue = static_cast<bool>(target.try_as<winrt::IPropertyValue>());
    const int32_t count = view.Count();
    for (int32_t index = 0; index < count; ++index)
    {
        if (IsDisplayedItemMatch(view.GetAt(index), target, isValue))
        {
            return index;
        }
    }

    return -1;
}

// Values by value (a fresh box each read), reference items by COM identity, not ABI-pointer
// equality. Group headers are projection entries, never app items.
bool TableView::IsDisplayedItemMatch(winrt::IInspectable const& row, winrt::IInspectable const& target, bool targetIsValue) const
{
    auto const candidate = UnwrapDataItem(row);
    if (!candidate || !target || TryGetGroupedEntry(candidate))
    {
        return false;
    }
    return targetIsValue ? SameGroupKey(candidate, target) : SameInspectableIdentity(candidate, target);
}

// ----- The single writer -----

void TableView::ApplySelection(int32_t index, bool measureTip)
{
    bool validRequest = index >= -1;
    if (!CanSelectRows())
    {
        index = -1;
        validRequest = false;
    }

    if (index >= 0 && index >= GetItemsSourceCount())
    {
        index = -1;
        validRequest = false;
    }

    const bool accepted = m_telemetrySession.active && measureTip && !m_isRestoringSelection &&
        validRequest && m_lastPublishedIndex != index;
    const auto version = m_selectionVersion;
    const auto sourceGeneration = m_rowMetadataGeneration;
    ActionTip tip{ *this, TableViewTip::Operation::Selection, TableViewTip::Stage::Selection, accepted };
    try
    {
        if (index < 0 && !m_selectionModel)
        {
            // Nothing selected and no model yet - nothing to clear, but publish so the projections
            // start out agreeing with the model.
            m_stickySelectedItem.set(nullptr);
            m_stickySelectedIdentity.clear();
            PushSelectionProperties();
            return;
        }

        EnsureSelectionModel();

        if (index < 0)
        {
            CallSelectionModel([&]() { m_selectionModel.get().ClearSelection(); });
        }
        else
        {
            CallSelectionModel([&]() { m_selectionModel.get().Select(index); });
        }

        // Capture the intentional selection by object identity. This is the single selection writer, so
        // every gesture / programmatic set / restore passes through here; the anchor otherwise moves only
        // in OnSelectionModelSelectionChanged (incremental clear outside a restore). A Reset-driven clear
        // runs under the restore flag, keeping it for the identity restore. Item and key are read from the
        // model's final selection: a SelectionChanged handler may have selected another row meanwhile.
        const int32_t selectedIndex = index >= 0 ? SelectedIndexInternal() : -1;
        m_stickySelectedItem.set(selectedIndex >= 0 ? SelectedItemForIndex(selectedIndex) : nullptr);
        m_stickySelectedIdentity = (selectedIndex >= 0 && m_stickySelectedItem.get()) ? HierarchyIdentityForIndex(selectedIndex) : winrt::hstring{};

        // The model raises SelectionChanged only when the selection actually moved; publish here too so
        // a rejected write still leaves the DPs agreeing with the model.
        PushSelectionProperties();
        if (accepted)
        {
            if (m_selectionVersion == version + 1 && m_rowMetadataGeneration == sourceGeneration &&
                m_lastPublishedIndex == index)
            {
                tip.Complete();
            }
            else
            {
                tip.Ignore(TableViewTip::IgnoreReason::Superseded);
            }
        }
    }
    catch (...)
    {
        tip.Escaping(TableViewTip::CurrentFault());
        throw;
    }
}

void TableView::OnSelectionModelSelectionChanged(
    const winrt::SelectionModel& /*sender*/,
    const winrt::SelectionModelSelectionChangedEventArgs& /*args*/)
try
{
    const int32_t newIndex = SelectedIndexInternal();
    auto const newItem = SelectedItemInternal();
    auto const deselectedItem = UnwrapDataItem(SelectedItem());
    auto const selectedItem = UnwrapDataItem(newItem);

    auto const deselectedRow = FindRealizedRowForIndex(m_lastPublishedIndex);
    auto const selectedRow = FindRealizedRowForIndex(newIndex);
    m_lastPublishedIndex = newIndex;

    // Arm the guard BEFORE any DP write. Both the row IsSelected pushes below and
    // PushSelectionProperties notify synchronously, so an observer can select something else from
    // inside either one. When that happens the nested pass has already published and raised for the
    // newer selection; finishing this one would overwrite it and raise a bogus delta.
    const uint32_t version = ++m_selectionVersion;

    // Restamp before notifying, so a handler that walks the rows sees settled chrome.
    if (deselectedRow)
    {
        winrt::get_self<TableViewRow>(deselectedRow)->SetIsSelectedInternal(false);
    }

    if (selectedRow)
    {
        winrt::get_self<TableViewRow>(selectedRow)->SetIsSelectedInternal(true);
    }

    if (m_selectionVersion != version)
    {
        return;
    }

    // While a reload is being restored, SelectionModel::Source clears before the stashed item is
    // re-selected. Chrome is already settled above; suppressing the rest keeps that round trip from
    // publishing a transient null and raising a clear-then-reselect pair for a selection that never
    // actually changed. ResolveSelectionAfterSourceChange publishes once when it finishes.
    if (m_isRestoringSelection)
    {
        return;
    }

    // Outside a restore, a model clear means the row left the view (a removal, or a group or subtree
    // collapse). Drop the anchor so a later Reset doesn't resurrect it.
    if (newIndex < 0)
    {
        m_stickySelectedItem.set(nullptr);
        m_stickySelectedIdentity.clear();
    }

    PushSelectionProperties();
    if (m_selectionVersion != version)
    {
        return;
    }

    RaiseSelectionAutomationEvents(deselectedRow, deselectedItem, selectedRow, selectedItem);
    RaiseSelectionChanged(newItem);
}
catch (...)
{
    // SelectionModel called this through the ABI, which drops the exception's tag; CallSelectionModel restores it.
    // Outside such a call nothing would consume it.
    if (m_selectionModelCallDepth) { m_selectionModelAppFault = TableViewTip::CurrentAppFaultHop(); }
    throw;
}

void TableView::PushSelectionProperties()
{
    // Property observers can change the selection model while these properties are published.
    // Read the index once and derive the item from it: each SelectedIndexInternal() call builds an
    // IndexPath, and SelectedItemInternal() would read it again.
    const auto version = m_selectionVersion;
    const int32_t index = SelectedIndexInternal();
    auto const item = SelectedItemForIndex(index);
    if (m_selectionVersion != version)
    {
        return;
    }

    // Only app property observers and bindings run from these writes; a throw from them is the app's.
    try
    {
        if (SelectedIndex() != index)
        {
            SelectedIndex(index);
        }

        if (m_selectionVersion != version)
        {
            return;
        }

        if (!SameInspectableIdentity(SelectedItem(), item))
        {
            SelectedItem(item);
        }
    }
    catch (...)
    {
        TableViewTip::RethrowAppFault(TableViewTip::AppFaultKind::Callback);
    }
}

winrt::TableViewRow TableView::FindRealizedRowForIndex(int32_t index)
{
    if (index < 0)
    {
        return nullptr;
    }

    if (auto const repeater = m_rowsRepeater.get())
    {
        // TryGetElement only returns containers the repeater currently considers realized, so this
        // cannot hand back a pooled ghost.
        return repeater.TryGetElement(index).try_as<winrt::TableViewRow>();
    }

    return nullptr;
}

void TableView::RaiseSelectionChanged(winrt::IInspectable const& addedItem)
{
    // `removed` is the last item actually REPORTED, so a superseded transition's removal still
    // surfaces exactly once rather than being lost with the suppressed event.
    //
    // Single-selection only: the delta is derived from one cached item. Under Multiple this
    // short-circuit would SILENTLY suppress a real change whose first item happened not to move -
    // selecting a second row while the first stays selected. Multiple must diff the selected sets
    // instead, the way Selector does; SelectionModelSelectionChangedEventArgs carries no delta.
    auto const removedItem = m_lastRaisedSelectedItem.get();
    if (SameInspectableIdentity(removedItem, addedItem))
    {
        return;
    }

    m_lastRaisedSelectedItem.set(addedItem);
    ++m_selectionSequence;

    std::vector<winrt::IInspectable> added;
    if (addedItem)
    {
        added.push_back(addedItem);
    }

    std::vector<winrt::IInspectable> removed;
    if (removedItem)
    {
        removed.push_back(removedItem);
    }

    // The platform args type, not a bespoke one, so a handler can be shared with ListView.
    // Constructor order is (removedItems, addedItems).
    auto const args = winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs{
        winrt::single_threaded_vector<winrt::IInspectable>(std::move(removed)),
        winrt::single_threaded_vector<winrt::IInspectable>(std::move(added)) };

    try { m_selectionChangedEventSource(*this, args); }
    catch (...) { TableViewTip::RethrowAppFault(TableViewTip::AppFaultKind::Callback); }
}

void TableView::RaiseSelectionAutomationEvents(
    winrt::TableViewRow const& deselectedRow,
    winrt::IInspectable const& deselectedItem,
    winrt::TableViewRow const& selectedRow,
    winrt::IInspectable const& selectedItem)
{
    // Container-level first: it is the only signal available when the selected row is unrealized
    // and there is no row peer to raise a per-element event on.
    if (winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::SelectionPatternOnInvalidated))
    {
        if (auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(*this))
        {
            peer.RaiseAutomationEvent(winrt::AutomationEvents::SelectionPatternOnInvalidated);
        }
    }

    // FromElement returns an existing peer or null - it never forces one into existence.
    if (selectedRow &&
        winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::SelectionItemPatternOnElementSelected))
    {
        if (auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(selectedRow))
        {
            if (IsResolvableSelectionAnnouncementRow(*this, selectedRow, peer, selectedItem))
            {
                peer.RaiseAutomationEvent(winrt::AutomationEvents::SelectionItemPatternOnElementSelected);
            }
        }
    }

    if (deselectedRow &&
        winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::SelectionItemPatternOnElementRemovedFromSelection))
    {
        if (auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(deselectedRow))
        {
            if (IsResolvableSelectionAnnouncementRow(*this, deselectedRow, peer, deselectedItem))
            {
                peer.RaiseAutomationEvent(winrt::AutomationEvents::SelectionItemPatternOnElementRemovedFromSelection);
            }
        }
    }

    // Narrator keys off the IsSelected property change, not only the pattern events above;
    // TreeViewItem raises both for the same reason.
    if (winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::PropertyChanged))
    {
        if (selectedRow)
        {
            if (auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(selectedRow))
            {
                if (IsResolvableSelectionAnnouncementRow(*this, selectedRow, peer, selectedItem))
                {
                    peer.RaisePropertyChangedEvent(
                        winrt::SelectionItemPatternIdentifiers::IsSelectedProperty(),
                        box_value(false),
                        box_value(true));
                }
            }
        }

        if (deselectedRow)
        {
            if (auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(deselectedRow))
            {
                if (IsResolvableSelectionAnnouncementRow(*this, deselectedRow, peer, deselectedItem))
                {
                    peer.RaisePropertyChangedEvent(
                        winrt::SelectionItemPatternIdentifiers::IsSelectedProperty(),
                        box_value(true),
                        box_value(false));
                }
            }
        }
    }
}

// ----- Property-changed callbacks -----

void TableView::OnSelectionModePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& /*args*/)
{
    if (!CanSelectRows())
    {
        // Turning selection off is an explicit app action: clear, and drop anything held for a
        // reload so it cannot resurrect after the app asked for nothing to be selected.
        ClearPendingSelection();
        ApplySelection(-1);
    }
}


// ----- Source changes -----

void TableView::UpdateSelectionCollectionChangedSubscription()
{
    winrt::ItemsSourceView view{ nullptr };
    if (auto const repeater = m_rowsRepeater.get())
    {
        view = repeater.ItemsSourceView();
    }

    if (m_selectionCollectionChangedRevoker && SameInspectableIdentity(view, m_selectionCollectionChangedView.get()))
    {
        return;
    }

    // auto_revoke drops the prior source's subscription.
    m_selectionCollectionChangedRevoker = {};
    m_selectionCollectionChangedView.set(nullptr);

    if (view)
    {
        m_selectionCollectionChangedRevoker = view.CollectionChanged(
            winrt::auto_revoke, { get_weak(), &TableView::OnSelectionItemsSourceCollectionChanged });
        m_selectionCollectionChangedView.set(view);
    }
}

void TableView::UpdateSelectionResetDetectorSubscription()
{
    winrt::ItemsSourceView view{ nullptr };
    if (auto const repeater = m_rowsRepeater.get())
    {
        view = repeater.ItemsSourceView();
    }

    if (m_selectionResetDetectorRevoker && SameInspectableIdentity(view, m_selectionResetDetectorView.get()))
    {
        return;
    }

    // auto_revoke drops the prior source's subscription.
    m_selectionResetDetectorRevoker = {};
    m_selectionResetDetectorView.set(nullptr);

    if (view)
    {
        m_selectionResetDetectorRevoker = view.CollectionChanged(
            winrt::auto_revoke, { get_weak(), &TableView::OnSelectionSourceReset });
        m_selectionResetDetectorView.set(view);
    }
}

void TableView::OnSelectionSourceReset(
    const winrt::IInspectable& /*sender*/,
    const winrt::NotifyCollectionChangedEventArgs& args)
{
    if (IsReleased())
    {
        return;
    }

    if (args.Action() == winrt::NotifyCollectionChangedAction::Remove)
    {
        // Runs before the model drops the selected index, which it would publish as a clear.
        if (m_isRestoringSelection || m_resetSelectionRestorePending || m_moveSelectionRestorePending)
        {
            return;
        }

        auto const sticky = m_stickySelectedItem.get();
        auto const queue = winrt::DispatcherQueue::GetForCurrentThread();
        if (!queue || !sticky || args.OldStartingIndex() < 0 || args.OldStartingIndex() != SelectedIndexInternal() || !IsItemInViewSource(sticky))
        {
            return;
        }

        m_pendingSelectedItem.set(sticky);
        m_pendingSelectedIdentity = m_stickySelectedIdentity;
        m_isRestoringSelection = true;
        m_moveSelectionRestorePending = true;

        auto weakThis = get_weak();
        queue.TryEnqueue([weakThis]()
        {
            if (auto strongThis = weakThis.get(); strongThis && !strongThis->IsReleased())
            {
                strongThis->FinishMoveSelectionRestore();
            }
        });
        return;
    }

    // Only a Reset drops the model's indices wholesale (an Add/Remove shifts the selected index and
    // SelectionModel reconciles it in place, so selection survives without help). This must run
    // FIRST, before the model reconciles the same Reset - else the app sees a spurious
    // SelectionChanged clearing the selection, immediately followed by another restoring it.
    if (args.Action() != winrt::NotifyCollectionChangedAction::Reset)
    {
        return;
    }

    // A reload restore already owns the stash/suppress protocol; don't stack a second one.
    if (m_isRestoringSelection || m_resetSelectionRestorePending)
    {
        return;
    }

    auto const sticky = m_stickySelectedItem.get();
    if (!sticky)
    {
        return;
    }

    // Stash by identity and arm the restore. Setting m_isRestoringSelection now suppresses the
    // transient clear the model is about to publish, so the restore reads as one atomic event (or
    // as silence when the same row is re-selected) rather than a clear-then-reselect pair.
    m_pendingSelectedItem.set(sticky);
    m_pendingSelectedIdentity = m_stickySelectedIdentity;
    m_isRestoringSelection = true;
    m_resetSelectionRestorePending = true;
}

void TableView::OnSelectionItemsSourceCollectionChanged(
    const winrt::IInspectable& /*sender*/,
    const winrt::IInspectable& args)
{
    if (IsReleased())
    {
        return;
    }

    if (m_moveSelectionRestorePending)
    {
        // The row's own removal: wait for it to come back. Any other change but its return also waits,
        // except a Reset, after which the identity lookup below is as good as it gets.
        auto const changeArgs = args.try_as<winrt::NotifyCollectionChangedEventArgs>();
        auto const action = changeArgs ? changeArgs.Action() : winrt::NotifyCollectionChangedAction::Reset;
        if (action == winrt::NotifyCollectionChangedAction::Remove)
        {
            return;
        }

        if (action == winrt::NotifyCollectionChangedAction::Add)
        {
            auto const pending = UnwrapDataItem(m_pendingSelectedItem.get());
            auto const repeater = m_rowsRepeater.get();
            auto const view = repeater ? repeater.ItemsSourceView() : nullptr;
            const int32_t index = changeArgs.NewStartingIndex();
            const bool isPendingRow = pending && view && index >= 0 && index < view.Count() &&
                IsDisplayedItemMatch(view.GetAt(index), pending, static_cast<bool>(pending.try_as<winrt::IPropertyValue>()));
            if (!isPendingRow)
            {
                m_lastPublishedIndex = SelectedIndexInternal();
                RestampAllRealizedRowSelection(m_lastPublishedIndex);
                return;
            }
        }

        FinishMoveSelectionRestore();
        return;
    }

    if (m_resetSelectionRestorePending)
    {
        // The model has now reconciled the Reset (this handler is subscribed after it), so the view
        // is settled and the identity lookup is valid. Restore the stashed item: DrainPendingSelection
        // re-selects it when it survived the reshape, or clears when the filter removed it. Mirrors
        // ResolveSelectionAfterSourceChange - drain under the restoring flag so the internal write is
        // suppressed, then publish exactly once.
        m_resetSelectionRestorePending = false;
        DrainPendingSelection();
        m_isRestoringSelection = false;
        PublishRestoredSelection();
        return;
    }

    // SelectionModel has already reconciled the index - and deliberately does not raise when an
    // insert merely shifts it. All that is left is the chrome: ItemsRepeater re-indexes its
    // realized containers around now, so re-derive every one of them rather than trusting the
    // index any single row was last stamped against.
    m_lastPublishedIndex = SelectedIndexInternal();
    RestampAllRealizedRowSelection(m_lastPublishedIndex);
    PushSelectionProperties();
}

void TableView::FinishMoveSelectionRestore()
{
    if (!std::exchange(m_moveSelectionRestorePending, false))
    {
        return;
    }

    // Re-selects the row where it is now, or clears when it left the view, and publishes once: a row a
    // live view moved stays selected without a SelectionChanged.
    DrainPendingSelection();
    m_isRestoringSelection = false;
    PublishRestoredSelection();
}

void TableView::PublishRestoredSelection()
{
    m_lastPublishedIndex = SelectedIndexInternal();
    RestampAllRealizedRowSelection(m_lastPublishedIndex);
    PushSelectionProperties();

    // The restore suppressed the model's own UIA events; announce only a real change of item, so a
    // row that merely moved stays silent.
    auto const item = SelectedItemInternal();
    if (!SameInspectableIdentity(m_lastRaisedSelectedItem.get(), item))
    {
        RaiseSelectionAutomationEvents(nullptr, nullptr, FindRealizedRowForIndex(m_lastPublishedIndex), UnwrapDataItem(item));
    }
    RaiseSelectionChanged(item);
}

// A deleted item has left the view's source collection; an item the view only moved or filtered out has not.
bool TableView::IsItemInViewSource(winrt::IInspectable const& item) const
{
    if (!m_collectionViewShaping || !item)
    {
        return false;
    }

    try
    {
        if (auto const hierarchy = m_collectionViewShaping.get().try_as<ICollectionViewHierarchySource>())
        {
            BOOLEAN contains = FALSE;
            winrt::check_hresult(hierarchy->ContainsItem(static_cast<::IInspectable*>(winrt::get_abi(item)), &contains));
            return contains;
        }
        uint32_t index = 0;
        auto const source = m_collectionViewShaping.get().SourceCollection();
        if (auto const vector = source.try_as<winrt::Windows::Foundation::Collections::IVector<winrt::IInspectable>>())
        {
            return vector.IndexOf(item, index);
        }
        if (auto const bindable = source.try_as<winrt::Microsoft::UI::Xaml::Interop::IBindableVector>())
        {
            return bindable.IndexOf(item, index);
        }
    }
    catch (...)
    {
        // An app collection that fails a lookup: treat the row as deleted, the default behavior.
        TVDiag::LogRetailF(L"[TableView] Source membership lookup failed (HRESULT 0x%08X).",
            static_cast<unsigned int>(winrt::to_hresult()));
    }
    return false;
}

void TableView::RestampAllRealizedRowSelection()
{
    RestampAllRealizedRowSelection(SelectedIndexInternal());
}

void TableView::RestampAllRealizedRowSelection(int32_t selectedIndex)
{
    // The index is passed in because SelectedIndexInternal() builds an IndexPath per call, and this
    // runs once per realized row on every collection notification.
    ForEachRealizedRow([this, selectedIndex](winrt::TableViewRow const& row)
        {
            RefreshRowSelectionState(row, selectedIndex);
        });
}

void TableView::StashSelectionForReload()
{
    if (m_pendingSelectedItem.get())
    {
        return;
    }

    if (auto const item = SelectedItemInternal())
    {
        m_pendingSelectedItem.set(item);
    }
}

void TableView::ResolveSelectionAfterSourceChange()
{
    // Create the model before anything else subscribes. UpdateSelectionModelSource is a no-op while
    // the model is null, so leaving it lazy here would let this control register on the shared view
    // first and restamp rows from a not-yet-reconciled index. ItemsView constructs its model inline
    // for the same reason.
    EnsureSelectionModel();

    // A source/shape swap (grouped<->flat, an ItemsSource replacement) reassigns the model's Source,
    // which clears it. If nothing was explicitly stashed, seed the restore from the sticky anchor so
    // a selection that survives the swap by identity is preserved here too - the same guarantee the
    // in-place Reset path gives. A stale item (new dataset) simply resolves to -1 and clears.
    if (!m_pendingSelectedItem.get())
    {
        if (auto const sticky = m_stickySelectedItem.get())
        {
            m_pendingSelectedItem.set(sticky);
        }
    }

    const bool hasStashedSelection = m_pendingSelectedItem.get() != nullptr;

    {
        // Setting Source clears, and the drain then re-selects. Publishing between the two would
        // emit a transient null and a clear-then-reselect event pair for a selection that did not
        // actually change, so the whole restore is published once, at the end.
        ScopedFlag const restoring{ m_isRestoringSelection, hasStashedSelection };

        // Detector first, then model, then the restamp handler: the detector must observe a later
        // in-place Reset ahead of the model so it can capture the selection before the model drops
        // it, and the restamp handler must observe after the model so it restores against a
        // reconciled view.
        UpdateSelectionResetDetectorSubscription();
        // Model second: it must be subscribed to the shared view ahead of the restamp handler, so
        // that by the time OnSelectionItemsSourceCollectionChanged runs the index is reconciled.
        UpdateSelectionModelSource();
        UpdateSelectionCollectionChangedSubscription();

        // A selection held across a reload outranks the live one: the live value was resolved
        // against the source being replaced, whereas the held item is what was selected before.
        DrainPendingSelection();
    }

    m_lastPublishedIndex = SelectedIndexInternal();
    PushSelectionProperties();
    RestampAllRealizedRowSelection(m_lastPublishedIndex);

    // Only raises when the item actually differs from the last one reported, so a round trip that
    // restores the same selection stays silent.
    RaiseSelectionChanged(SelectedItemInternal());
}

// ----- Row plumbing -----

void TableView::RefreshRowSelectionState(winrt::TableViewRow const& row)
{
    RefreshRowSelectionState(row, SelectedIndexInternal());
}

void TableView::RefreshRowSelectionState(winrt::TableViewRow const& row, int32_t selectedIndex)
{
    if (!row)
    {
        return;
    }

    bool isSelected = false;
    if (selectedIndex >= 0)
    {
        if (auto const repeater = m_rowsRepeater.get())
        {
            // By INDEX, not item identity: a collection may hold the same object twice, and an
            // identity match would light up every row showing it.
            isSelected = repeater.GetElementIndex(row) == selectedIndex;
        }
    }

    winrt::get_self<TableViewRow>(row)->SetIsSelectedInternal(isSelected);
}

void TableView::OnRowPointerSelect(winrt::TableViewRow const& row)
{
    if (!row)
    {
        return;
    }

    if (auto const repeater = m_rowsRepeater.get())
    {
        const auto index = repeater.GetElementIndex(row);
        if (index >= 0)
        {
            // SelectRowIndexFromInteraction gates on SelectionMode.
            SelectRowIndexFromInteraction(index);
        }
    }
}

void TableView::SelectRowIndexFromInteraction(int32_t index)
{
    // Ctrl toggles, matching SingleSelector::OnInteractedAction and ListViewBase. Without it there
    // is no pointer or keyboard gesture that can clear a selection once one is made - the app would
    // have to call DeselectAll. Read live rather than off the args, as ItemsView's interaction
    // layer does, so the row's pointer handlers do not have to carry modifier state.
    const bool isControlDown =
        (winrt::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::VirtualKey::Control) &
            winrt::CoreVirtualKeyStates::Down) == winrt::CoreVirtualKeyStates::Down;

    SelectRowIndexFromInteraction(index, isControlDown);
}

void TableView::SelectRowIndexFromInteraction(int32_t index, bool toggle)
{
    if (!CanSelectRows())
    {
        // A user gesture while selection is off is a no-op.
        return;
    }

    // Group headers share the flat projection's index space with data rows but are not selectable.
    // Keyboard navigation legitimately lands focus on a header (to expand/collapse it); when it
    // does, leave the existing data selection untouched rather than moving it to - or clearing it
    // against - a header index. Selection-follows-focus resumes on the next data row.
    if (index >= 0 && IsGroupHeaderRow(index))
    {
        return;
    }

    // An explicit gesture settles the question - drop anything held for a reload.
    if (toggle && IsSelected(index))
    {
        ApplyExplicitSelection(-1);
        return;
    }

    ApplyExplicitSelection(index);
}

void TableView::SelectRowIndexFromKeyboardFocus(int32_t index)
{
    SelectRowIndexFromInteraction(index, false /* toggle */);
}

// ----- Public API -----
void TableView::Select(int32_t index)
{
    if (index < 0)
    {
        // Explicit "select nothing".
        DeselectAll();
        return;
    }

    // Reject rather than coerce. ApplySelection turns an unresolvable index into "clear", which is
    // right for a coercion path but wrong here: Select(999) must not wipe an existing selection.
    // ItemsView::Select is a straight pass-through to SelectionModel and never clears either.
    if (!CanSelectRows() || index >= GetItemsSourceCount())
    {
        return;
    }

    // A group header shares the flat projection's index space with data rows but is not selectable,
    // so it is rejected here. Without this the internal GroupedEntry would reach the app.
    if (IsGroupHeaderRow(index))
    {
        return;
    }

    ApplyExplicitSelection(index);
}

void TableView::Deselect(int32_t index)
{
    // Only clears when `index` IS the selection, so a stale call cannot clobber a newer one. While a move or reset restore
    // is pending the model has dropped the selection that SelectedIndex still names: that index is the selection too.
    const bool isPublishedPendingSelection = (m_moveSelectionRestorePending || m_resetSelectionRestorePending) &&
        index >= 0 && index == SelectedIndex();
    if (isPublishedPendingSelection || IsSelected(index))
    {
        ApplyExplicitSelection(-1);
    }
}

bool TableView::IsSelected(int32_t index)
{
    // Ask the model rather than comparing against the single selected index, so this stays correct
    // when Multiple lands. The guard is required: SelectionModel::IsSelected asserts on index < 0.
    if (index < 0 || !m_selectionModel || index >= GetItemsSourceCount())
    {
        return false;
    }

    auto const selected = m_selectionModel.get().IsSelected(index);
    return selected && selected.Value();
}

void TableView::DeselectAll()
{
    ApplyExplicitSelection(-1);
}

void TableView::ApplyExplicitSelection(int32_t index)
{
    ++m_explicitSelectionRequest;
    // An accepted request outranks a held or pending restore: drop the stash, and end the restore's
    // suppression so it neither re-selects the old item nor clears this one when it completes.
    ClearPendingSelection();
    const bool wasMoveRestore = std::exchange(m_moveSelectionRestorePending, false);
    const bool wasResetRestore = std::exchange(m_resetSelectionRestorePending, false);
    const bool supersedesRestore = wasMoveRestore || wasResetRestore;
    if (supersedesRestore)
    {
        m_isRestoringSelection = false;
    }

    ApplySelection(index, true);

    if (supersedesRestore)
    {
        // The model may not have changed (a clear of a selection it already dropped); publish what the
        // suppressed restore withheld.
        PublishRestoredSelection();
    }
}

// ----- Item lookup and bring-into-view -----

// The displayed projection, also before Loaded and after Unloaded drained the repeater.
winrt::ItemsSourceView TableView::DisplayedRowsView() const
{
    if (auto const repeater = m_rowsRepeater.get())
    {
        if (auto const view = repeater.ItemsSourceView())
        {
            return view;
        }
    }
    if (m_rowsItemsSourceView)
    {
        return m_rowsItemsSourceView.get();
    }
    if (auto const flattener = m_rowFlattener)
    {
        return flattener->ItemsSourceView();
    }
    return nullptr;
}

int32_t TableView::IndexOf(winrt::IInspectable const& item)
{
    auto const view = item ? DisplayedRowsView() : nullptr;
    if (!view)
    {
        return -1;
    }

    auto const target = UnwrapDataItem(item);
    const bool isValue = static_cast<bool>(target.try_as<winrt::IPropertyValue>());

    // The view's own lookup answers for reference items when it finds the same object. A boxed value
    // can be a different box than the one in the source, and the view may match by equality (two
    // equal records), so anything else is scanned.
    if (!isValue)
    {
        try
        {
            const int32_t index = view.IndexOf(target);
            if (index < 0)
            {
                return -1;
            }
            if (IsDisplayedItemMatch(view.GetAt(index), target, false))
            {
                return index;
            }
        }
        catch (...)
        {
        }
    }

    const int32_t count = view.Count();
    for (int32_t index = 0; index < count; ++index)
    {
        if (IsDisplayedItemMatch(view.GetAt(index), target, isValue))
        {
            return index;
        }
    }
    return -1;
}

int32_t TableView::DisplayedRowCount() const
{
    auto const view = DisplayedRowsView();
    return view ? view.Count() : 0;
}

void TableView::StartBringItemIntoView(int32_t index, winrt::BringIntoViewOptions const& options)
{
    if (index < 0 || index >= DisplayedRowCount())
    {
        throw winrt::hresult_invalid_argument();
    }

    ++m_bringIntoViewRequest;
    m_pendingBringIntoViewByItem = false;
    m_pendingBringIntoViewItem.set(nullptr);
    StartPendingBringIntoView(index, options);
}

void TableView::StartBringItemIntoView(winrt::IInspectable const& item, winrt::BringIntoViewOptions const& options)
{
    const uint64_t request = ++m_bringIntoViewRequest;
    // Supersedes an earlier request even when this one turns out to be a no-op.
    CancelPendingBringItemIntoView();
    if (!item)
    {
        return;
    }

    // Expanding raises the group events, which must not run inside measure or arrange; a bulk request posted
    // before this one must apply first; and a GroupExpanding handler's own group expands only after it returns, so
    // expanding from inside the handler would raise the inner group's event first. Posted whole, as ExpandGroup is.
    if (IsInLayoutCallback() || m_deferredBulkExpansions > 0 || !m_groupsRaisingExpanding.empty())
    {
        if (auto const queue = DispatcherQueue())
        {
            if (queue.TryEnqueue([weakThis = get_weak(), item, options, request]()
                {
                    if (auto const strongThis = weakThis.get();
                        strongThis && !strongThis->IsReleased() && request == strongThis->m_bringIntoViewRequest)
                    {
                        strongThis->BringItemIntoViewCore(item, options, request);
                    }
                }))
            {
                return;
            }
        }
    }
    BringItemIntoViewCore(item, options, request);
}

void TableView::BringItemIntoViewCore(winrt::IInspectable const& item, winrt::BringIntoViewOptions const& options, uint64_t request)
{
    auto const flattener = m_rowFlattener;
    if (flattener && IsGroupedRowSource())
    {
        auto const target = UnwrapDataItem(item);
        const bool isValue = static_cast<bool>(target.try_as<winrt::IPropertyValue>());
        auto const path = flattener->TryGetGroupPathOfItem(
            [this, &target, isValue](winrt::IInspectable const& row) { return IsDisplayedItemMatch(row, target, isValue); });
        if (!path)
        {
            return;
        }

        // Outermost first. Each expansion raises GroupExpanding, whose handler can change the source, start another
        // request, or swap ItemsSource; a superseded request stops, and a group the handler removed is skipped.
        const uint64_t generation = m_rowMetadataGeneration;
        for (auto const& groupIdentity : *path)
        {
            auto const provider = m_tableViewSourceRowMetadata;
            if (!provider || generation != m_rowMetadataGeneration || request != m_bringIntoViewRequest)
            {
                return;
            }
            auto const expansionIdentity = provider->GetGroupExpansionIdentity(groupIdentity);
            TableViewGroupExpansionInfo info{};
            if (!expansionIdentity.empty() && provider->TryGetGroupExpansionInfo(expansionIdentity, info) && !info.IsExpanded)
            {
                ApplyGroupExpansionByIdentity(expansionIdentity, true, generation, BulkExpansionAxis::Groups, m_groupBulkExpansionGeneration);
            }
        }
        if (generation != m_rowMetadataGeneration || request != m_bringIntoViewRequest)
        {
            return;
        }
    }

    // Under groups the request stays pending even when the item is still hidden (a GroupExpanding handler collapsed
    // a group again); the first attempt drops it if it is.
    const int32_t index = IndexOf(item);
    if (index < 0 && !(flattener && IsGroupedRowSource()))
    {
        return;
    }
    m_pendingBringIntoViewItem.set(item);
    m_pendingBringIntoViewByItem = true;
    StartPendingBringIntoView(index, options);
}

void TableView::StartPendingBringIntoView(int32_t index, winrt::BringIntoViewOptions const& options)
{
    // Always started on a later turn, as the name says: a source change made right after the call
    // (in the same turn) cancels it instead of scrolling the new rows.
    m_pendingBringIntoViewIndex = index;
    m_pendingBringIntoViewOptions = options;
    m_bringIntoViewIssued = false;
    m_bringIntoViewPassesLeft = s_bringIntoViewPasses;
    m_bringIntoViewWaitsLeft = s_bringIntoViewWaits;
    ArmPendingBringIntoView();
    PostPendingBringIntoViewAttempt();
}

void TableView::PostPendingBringIntoViewAttempt()
{
    if (auto const queue = DispatcherQueue())
    {
        queue.TryEnqueue([weakThis = get_weak()]()
        {
            if (auto const strongThis = weakThis.get(); strongThis && !strongThis->IsReleased() && strongThis->HasPendingBringIntoView())
            {
                strongThis->RunPendingBringIntoViewAttempt();
            }
        });
    }
}

void TableView::RunPendingBringIntoViewAttempt()
{
    // UpdateLayout inside an attempt raises LayoutUpdated synchronously; a nested attempt would
    // consume the passes and cancel the request before the outer one issues the scroll.
    if (m_bringIntoViewAttemptInProgress)
    {
        return;
    }
    m_bringIntoViewAttemptInProgress = true;
    auto const reset = wil::scope_exit([this]() noexcept { m_bringIntoViewAttemptInProgress = false; });

    try
    {
        if (!HasPendingBringIntoView() || TryBringPendingItemIntoView())
        {
            CancelPendingBringItemIntoView();
        }
    }
    catch (...)
    {
        CancelPendingBringItemIntoView();
        TVDiag::LogRetailF(L"[TableView] A pending StartBringItemIntoView failed (HRESULT 0x%08X).",
            static_cast<unsigned int>(winrt::to_hresult()));
    }
}

void TableView::ArmPendingBringIntoView()
{
    if (m_pendingBringIntoViewLayoutToken.value)
    {
        return;
    }

    // LayoutUpdated is raised after the layout pass, so the repeater can realize the row here, and a
    // row positioned from estimated heights is checked again once the scroll has applied.
    m_pendingBringIntoViewLayoutToken = LayoutUpdated([weakThis = get_weak()](auto const&, auto const&)
    {
        if (auto const strongThis = weakThis.get())
        {
            strongThis->RunPendingBringIntoViewAttempt();
        }
    });
}

void TableView::CancelPendingBringItemIntoView()
{
    m_pendingBringIntoViewIndex = -1;
    m_pendingBringIntoViewOptions = nullptr;
    m_pendingBringIntoViewByItem = false;
    m_pendingBringIntoViewItem.set(nullptr);
    m_bringIntoViewIssued = false;
    RevokePendingBringIntoViewLayout();
}

void TableView::RevokePendingBringIntoViewLayout()
{
    if (m_pendingBringIntoViewLayoutToken.value)
    {
        LayoutUpdated(m_pendingBringIntoViewLayoutToken);
        m_pendingBringIntoViewLayoutToken = {};
    }
}

// Where the request asked for the row: fully inside the body viewport, and at the requested vertical
// alignment unless the scroll extent cannot reach it.
bool TableView::IsBringIntoViewSatisfied(winrt::FrameworkElement const& element, winrt::BringIntoViewOptions const& options) const
{
    if (!IsRowElementArranged(element) || !IsRowElementInViewport(element))
    {
        return false;
    }
    auto const scroller = m_bodyScroller.get();
    const double ratio = options ? options.VerticalAlignmentRatio() : std::numeric_limits<double>::quiet_NaN();
    if (!scroller || !std::isfinite(ratio))
    {
        return true;
    }

    const double offset = scroller.VerticalOffset();
    if (offset <= 0.5 || offset >= scroller.ScrollableHeight() - 0.5)
    {
        return true;
    }
    try
    {
        const double top = element.TransformToVisual(scroller).TransformPoint({ 0.0f, 0.0f }).Y;
        const double desired = ratio * (scroller.ViewportHeight() - element.ActualHeight()) - options.VerticalOffset();
        return std::abs(top - desired) <= 1.0;
    }
    catch (winrt::hresult_error const&)
    {
        return true;
    }
}

// True when the request is finished (brought into view, verified, or no longer applicable).
bool TableView::TryBringPendingItemIntoView()
{
    auto const repeater = m_rowsRepeater.get();
    auto const view = repeater ? repeater.ItemsSourceView() : nullptr;
    if (!IsLoaded() || !repeater || !view || IsInLayoutCallback())
    {
        return false;
    }

    if (m_pendingBringIntoViewByItem)
    {
        const int32_t found = IndexOf(m_pendingBringIntoViewItem.get());
        if (found < 0)
        {
            // Not displayed (removed, filtered out, or under a group collapsed since): nothing to bring into view.
            return true;
        }
        if (found != m_pendingBringIntoViewIndex)
        {
            // The rows moved under the request: a scroll issued for the old row proves nothing about the new one.
            m_pendingBringIntoViewIndex = found;
            m_bringIntoViewIssued = false;
        }
    }

    const uint64_t request = m_bringIntoViewRequest;
    const int32_t index = m_pendingBringIntoViewIndex;
    auto const requested = m_pendingBringIntoViewOptions;
    if (index < 0 || index >= view.Count())
    {
        // The rows changed underneath the request; there is nothing left to bring into view.
        return true;
    }

    // Once issued, later layout passes verify the real position. Rows away from the realized range
    // are placed from estimated heights, so the first scroll can land short; it is re-issued a
    // bounded number of times, but only after the previous scroll has applied.
    auto const scroller = m_bodyScroller.get();
    if (m_bringIntoViewIssued)
    {
        auto const realized = repeater.TryGetElement(index).try_as<winrt::FrameworkElement>();
        if (realized && repeater.GetElementIndex(realized) == index && IsBringIntoViewSatisfied(realized, requested))
        {
            return true;
        }
        const double offset = scroller ? scroller.VerticalOffset() : 0.0;
        if (std::abs(offset - m_bringIntoViewIssueOffset) < 0.5 && m_bringIntoViewWaitsLeft-- > 0)
        {
            return false;
        }
        if (--m_bringIntoViewPassesLeft <= 0)
        {
            return true;
        }
    }

    // As ItemsView: realize, lay out so the element has its real position and size, then re-validate,
    // because the layout runs app code that can change the rows or recycle the element. An element made here is the
    // repeater's anchor: an early return releases it, and the StartBringIntoView below does on success.
    MadeRowsAnchor madeAnchor{ *this };
    auto realizeElement = [&]()
    {
        auto realized = repeater.TryGetElement(index);
        if (!realized)
        {
            realized = madeAnchor.GetOrCreate(repeater, index);
        }
        return realized.try_as<winrt::FrameworkElement>();
    };
    auto element = realizeElement();
    if (!element)
    {
        return true;
    }
    element.UpdateLayout();
    if (m_pendingBringIntoViewIndex != index || m_bringIntoViewRequest != request)
    {
        // Cancelled or replaced by the app code that layout ran.
        return !HasPendingBringIntoView();
    }
    if (repeater.ItemsSourceView() != view || index >= view.Count())
    {
        return true;
    }
    if (repeater.GetElementIndex(element) != index)
    {
        // Recycled during that layout: lay the replacement out too, and check again.
        element = realizeElement();
        if (!element)
        {
            return true;
        }
        element.UpdateLayout();
        if (repeater.ItemsSourceView() != view || index >= view.Count() || repeater.GetElementIndex(element) != index)
        {
            return true;
        }
    }

    // A copy, so the app's options object is never modified.
    winrt::BringIntoViewOptions bring;
    if (requested)
    {
        bring.AnimationDesired(requested.AnimationDesired());
        bring.HorizontalAlignmentRatio(requested.HorizontalAlignmentRatio());
        bring.VerticalAlignmentRatio(requested.VerticalAlignmentRatio());
        bring.HorizontalOffset(requested.HorizontalOffset());
        bring.VerticalOffset(requested.VerticalOffset());
        bring.TargetRect(requested.TargetRect());
    }
    if (m_bringIntoViewIssued)
    {
        // The corrective pass is a nudge from a nearby position, never an animation.
        bring.AnimationDesired(false);
    }

    // Without a target the full-width row would scroll the body horizontally to its leading edge
    // and under the frozen columns. Keep the current horizontal viewport; only the row's vertical
    // extent is brought into view. The column header band is outside the body scroller.
    if (!bring.TargetRect())
    {
        if (auto const bodyScroller = m_bodyScroller.get(); bodyScroller && bodyScroller.ViewportWidth() > 0.0)
        {
            const double viewportWidth = bodyScroller.ViewportWidth();
            double frozenWidth = ComputeLeadingFrozenWidth();
            if (!(frozenWidth < viewportWidth))
            {
                frozenWidth = 0.0;
            }
            bring.TargetRect(winrt::Rect{
                static_cast<float>(bodyScroller.HorizontalOffset() + frozenWidth), 0.0f,
                static_cast<float>(viewportWidth - frozenWidth), static_cast<float>(std::max(1.0, element.ActualHeight())) });
        }
    }

    m_bringIntoViewIssueOffset = scroller ? scroller.VerticalOffset() : 0.0;
    m_bringIntoViewWaitsLeft = s_bringIntoViewWaits;
    element.StartBringIntoView(bring);
    // That request released the anchor; a throw above leaves the release to madeAnchor.
    madeAnchor.Disown();
    m_bringIntoViewIssued = true;
    return false;
}
