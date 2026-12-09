// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <winrt/Microsoft.UI.Dispatching.h>

#include "TableViewRowInfo.h"
#include "RowExpansionModel.h"

// Lays the ICollectionView TableView displays out as the flat row list its ItemsRepeater realizes (WPF:
// ItemContainerGenerator). Never sorts, filters or groups: the view does. Rows are flat (the view itself)
// or grouped (a GroupedEntry header plus the data rows of each of the view's CollectionGroups).
// Group expansion state is this control's, never the view's: one view can feed several controls.
// UI-thread affine. Owned by one TableView.
class TableViewRowFlattener : public std::enable_shared_from_this<TableViewRowFlattener>
{
public:
    // owner (the TableView) holds the references to the view as tracker references. pinOwner returns it while it is
    // alive and not released (null after): only then are those references valid.
    TableViewRowFlattener(
        ITrackerHandleManager const* owner,
        std::function<winrt::IInspectable()> pinOwner,
        winrt::Microsoft::UI::Xaml::Data::ICollectionView const& view);
    ~TableViewRowFlattener();

    // Subscribes to the view and builds the first rows.
    void Start();

    winrt::Microsoft::UI::Xaml::Data::ICollectionView const& View() const noexcept { return m_view.get(); }

    // True when the rows include group headers.
    bool IsGrouped() const noexcept { return m_viewGroups != nullptr; }
    // True when the view's groups have subgroups (more than one GroupDescription), collapsed or not.
    bool HasSubgroups() const noexcept { return IsGrouped() && m_hasSubgroupRows; }

    winrt::ItemsSourceView ItemsSourceView() const noexcept { return m_itemsSourceView.get(); }
    // Null for flat rows: a row is its item. A new provider whenever the kind of rows changes.
    TableViewRowMetadataProvider RowMetadata();

    struct GroupInfo
    {
        winrt::hstring Identity;
        winrt::IInspectable Key{ nullptr };
        // The key's value identity, without the parent path or a duplicate suffix.
        winrt::hstring KeyIdentity;
        int32_t Level{ 0 };
        // The view's group object (TableViewGroupInfo.Group): the CollectionGroups element at the top level, else the
        // subgroup's ICollectionViewGroup.
        winrt::IInspectable Group{ nullptr };
        // A top-level group's inner ICollectionViewGroup (a multi-level view's), which also names it.
        winrt::IInspectable InnerGroup{ nullptr };
    };
    // The identity of the live group with this key: the first top-level group with it, else the only subgroup with it.
    // nullopt when not grouped, or when no top-level group and several subgroups have the key.
    std::optional<winrt::hstring> TryResolveGroupForKey(winrt::IInspectable const& key) const;
    // The identity of the live group whose group object is this one (by COM identity), at any level.
    // nullopt when not grouped or when the object is not a group of the current rows (a stale one).
    std::optional<winrt::hstring> TryResolveGroupForObject(winrt::IInspectable const& group) const;
    // The identities of the groups holding the first item that matches, outermost first. Reads every group's items
    // (app code). nullopt when not grouped or no bottom-level group holds such an item.
    std::optional<std::vector<winrt::hstring>> TryGetGroupPathOfItem(std::function<bool(winrt::IInspectable const&)> const& matches) const;

    // The view's items.
    uint32_t SourceRowCount() const;

    // Raised after the rows were rebuilt: a different ItemsSourceView or row-metadata provider, or a
    // group set rebuilt in place.
    void SetRowsChangedHandler(std::function<void()> handler) { m_rowsChanged = std::move(handler); }

    // A row's identity: the item's COM identity, unique among live objects.
    static winrt::hstring ObjectIdentity(winrt::IInspectable const& item);

    // --- Group headers (grouped rows) ---

    winrt::ItemsSourceView GroupedRows() const noexcept { return m_groupRowsView; }
    // Keyed by group identity (GroupedEntry::Identity).
    bool IsGroupExpanded(winrt::hstring const& groupIdentity) const;
    void SetGroupExpanded(winrt::hstring const& groupIdentity, bool isExpanded);
    // Move the baseline, so groups that do not exist yet arrive in that state too.
    void ExpandAllGroups();
    void CollapseAllGroups();
    // The groups the grouped rows were last built from, in display order.
    std::vector<GroupInfo> const& LiveGroups() const noexcept { return m_liveGroups; }
    GroupInfo const* TryGetLiveGroup(winrt::hstring const& groupIdentity) const;

private:
    enum class Kind { None, Flat, Grouped };

    // Rebuilds for the view's current grouping; coalesces requests raised while it runs.
    void Update();
    void UpdateCore();
    void RaiseRowsChanged() const;
    void AssertOnUiThread() const;
    void SetKind(Kind kind, winrt::ItemsSourceView const& rows);

    // --- The view's groups ---

    struct ViewGroup
    {
        winrt::hstring Identity;
        winrt::IInspectable Key{ nullptr };
        winrt::hstring KeyIdentity;
        // The group's GroupItems; null for a group that is only enumerable, read once into Snapshot.
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> Items{ nullptr };
        std::vector<winrt::IInspectable> Snapshot;
        // The CollectionGroups element.
        winrt::IInspectable Object{ nullptr };
        // The group object when it is itself an ICollectionViewGroup: a multi-level view's group, whose
        // GroupItems are its subgroups above the bottom level.
        winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup Inner{ nullptr };
    };
    // Follows the view's CollectionGroups object and updates the rows when it changed (the view started or stopped
    // grouping). Deferred (m_attachViewGroupsPending) while the groups are being attached, read or published or the
    // rows updated: those walks run app code that can raise PropertyChanged("CollectionGroups").
    void AttachViewGroups();
    // True when the CollectionGroups object changed.
    bool AttachViewGroupsNow();
    bool IsBusyWithGroups() const noexcept;
    bool CanAttachViewGroupsInUpdate() const noexcept;
    // Runs a deferred AttachViewGroups (and its Update) once nothing that defers it is on the stack.
    void RunPendingAttachViewGroups();
    // A view that returns a new CollectionGroups on every read and raises PropertyChanged("CollectionGroups") during
    // each read would re-attach forever. Each loop re-attaches at most this many times, then drops the request and keeps
    // the rows of the groups attached last.
    static constexpr int c_maxReattachesPerLoop = 8;
    // False (and the pending re-attach dropped and logged) once 'reattaches' reached c_maxReattachesPerLoop.
    bool WithinReattachCap(int reattaches) noexcept;
    void OnViewGroupsChanged(winrt::Windows::Foundation::Collections::CollectionChange change);
    void ReadViewGroupsNow() noexcept;
    void ReadViewGroups();
    // Updates the live groups and header rows of the top-level groups at these indexes of m_groups, whose group objects
    // were replaced over the same identity and items.
    void RefreshGroupObjects(std::vector<size_t> const& indexes);
    static winrt::hstring IdentityForKey(winrt::IInspectable const& key);

    // --- Grouped rows ---

    struct GroupSlice
    {
        winrt::hstring Identity;
        winrt::IInspectable Key{ nullptr };
        winrt::hstring KeyIdentity;
        std::vector<winrt::IInspectable> Items;
        // The header's count when it is not Items' size: a group above the bottom level whose leaves were not read.
        std::optional<int32_t> ItemCount;
        // Depth in a multi-level view; a group above the bottom level shows its subgroups, not its items.
        int32_t Level{ 0 };
        bool IsBottomLevel{ true };
        winrt::IInspectable Group{ nullptr };
        winrt::IInspectable InnerGroup{ nullptr };
    };
    // Called with each vector of the rows before it is read.
    using ObserveGroupVector = std::function<void(winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const&)>;
    static void AppendSubgroupSlices(
        winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup const& group,
        GroupSlice&& slice,
        std::vector<GroupSlice>& slices,
        bool leavesFromGroupItems,
        ObserveGroupVector const& observe,
        bool observeNested);
    static winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup AsParentGroup(
        winrt::IInspectable const& groupObject, std::vector<winrt::IInspectable> const& items);
    void AttachGroupRows();
    void DetachGroupRows();
    // Drops the grouped rows and the live groups once flat rows are shown.
    void ReleaseGroupRows();
    std::vector<GroupSlice> ReadGroupSlices(ObserveGroupVector const& observe = {}) const;
    std::vector<winrt::IInspectable> ReadGroupItems(winrt::hstring const& groupIdentity) const;
    void RebuildGroupRows();
    void OnGroupExpansionChanged(ShapingHelpers::RowExpansionModel::Change const& change);
    // Splices one group's rows in or out; false when the rows are not shaped as expected (Rebuild then).
    bool TryApplyGroupExpansionSplice(winrt::hstring const& intentKey, bool expand);
    void UnsubscribeFromGroupItems();
    static winrt::hstring GroupIntentKey(winrt::hstring const& groupIdentity);

    // Tracker references, so the GC sees the edges into the view: a view whose Filter captures the page that holds the
    // table must not keep them alive. Their handles belong to the owner, which each callback of the view pins.
    tracker_ref<winrt::Microsoft::UI::Xaml::Data::ICollectionView> m_view;
    std::function<winrt::IInspectable()> m_pinOwner;
    winrt::event_token m_viewPropertyChangedToken{};
    // The view implements ICollectionViewShaping: it raises a regroup as one Reset of complete groups.
    bool m_isShapingView{ false };
    // Affinity assertion only (chk).
    winrt::weak_ref<winrt::Microsoft::UI::Dispatching::DispatcherQueue> m_uiQueue{ nullptr };

    Kind m_kind{ Kind::None };
    tracker_ref<winrt::ItemsSourceView> m_flatView;
    tracker_ref<winrt::ItemsSourceView> m_itemsSourceView;
    // Weak: the provider holds this flattener. TableView keeps the current one alive.
    std::weak_ptr<ITableViewRowMetadataProvider> m_rowMetadata{};
    bool m_rowMetadataStale{ true };

    bool m_updating{ false };
    bool m_updatePending{ false };
    std::function<void()> m_rowsChanged{};

    // The view's CollectionGroups; null when the view is not grouped.
    winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> m_viewGroups{ nullptr };
    winrt::event_token m_viewGroupsChangedToken{};
    // Replaced while app code runs (a group VectorChanged reread): loops that call app code iterate a copy.
    std::vector<ViewGroup> m_groups;
    bool m_attachingViewGroups{ false };
    bool m_attachViewGroupsPending{ false };
    bool m_runningPendingAttach{ false };
    bool m_readingGroups{ false };
    bool m_readGroupsPending{ false };
    bool m_readGroupsQueued{ false };
    // Bumped whenever m_viewGroups is replaced or cleared, so a queued read of the old groups is dropped.
    uint32_t m_viewGroupsGeneration{ 0 };
    // m_viewGroups was replaced: the next read rebuilds the rows.
    bool m_viewGroupsReplaced{ false };

    bool m_groupRowsAttached{ false };
    winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> m_groupRows{
        winrt::single_threaded_observable_vector<winrt::IInspectable>() };
    winrt::ItemsSourceView m_groupRowsView{ nullptr };
    // Keyed by group identity, so it survives a view that recreates its groups.
    ShapingHelpers::RowExpansionModel m_groupExpansion;
    std::vector<GroupInfo> m_liveGroups;
    // The grouped rows hold subgroup headers, so one group's rows are not a single span.
    bool m_hasSubgroupRows{ false };
    struct GroupItemsSubscription
    {
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> Items{ nullptr };
        winrt::event_token Token{};
    };
    std::vector<GroupItemsSubscription> m_groupItemsSubscriptions;
    void SubscribeToGroupItems(winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& items);
    static void RevokeGroupItemsSubscriptions(std::vector<GroupItemsSubscription>& subscriptions) noexcept;
    // A change raised synchronously inside ReplaceAll is remembered and run once after unwind.
    bool m_groupRowsInFlight{ false };
    bool m_groupRowsPending{ false };
    bool m_groupRowsProfiled{ false };

};
