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
    bool IsGrouped() const noexcept { return static_cast<bool>(m_viewGroups); }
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
    // Raised while the grouped rows are rebuilt, before they change, with the identities a group object moved between:
    // the one it had and the one it takes (one of several groups with a key, after an earlier one left).
    void SetGroupsReassignedHandler(std::function<void(std::vector<winrt::hstring> const&)> handler) { m_groupsReassigned = std::move(handler); }

    // A row's identity: the item's COM identity, unique among live objects.
    static winrt::hstring ObjectIdentity(winrt::IInspectable const& item);
    // A group key's value identity, as ExpandGroup matches keys: a scalar by type and value, null, an IGrouping-style
    // Key property's value, else the object's identity.
    static winrt::hstring IdentityForKey(winrt::IInspectable const& key);
    // As above; identityObject receives the object whose address the identity is taken from (the key, or the value of
    // its Key property), or null for a scalar or null key. It must stay alive while the identity is kept.
    static winrt::hstring IdentityForKey(winrt::IInspectable const& key, winrt::IInspectable& identityObject);

    // Startup-only initial expansion, keyed by IdentityForKey. The owner bumps Version on every change.
    struct InitialGroupExpansionEntries
    {
        std::unordered_map<winrt::hstring, bool> Entries;
        uint64_t Version{ 0 };
    };
    // Shared with the owner, which edits the entries in place, so every build reads the current ones (also a build in
    // progress while app code runs). Applied silently (no Changed, no extra Reset) while the grouped rows are built, to a
    // group the first time its header is shown in this flattener's published rows, unless a bulk expansion was requested.
    // Headers already shown are not changed. Triggers no rebuild.
    void SetInitialGroupExpansion(std::shared_ptr<InitialGroupExpansionEntries const> entries) { m_initialGroupExpansion = std::move(entries); }
    // A bulk expansion was accepted for these rows (even one still deferred): initial expansion no longer applies.
    void SuppressInitialGroupExpansion() { m_bulkExpansionRequested = true; }
    // A bulk expansion requested for rows not published yet: they take that state silently before they are shown, also
    // when they are not grouped yet (it is applied when they are, and dropped if they are still flat when published).
    void RequestBulkExpansion(bool isExpanded);
    // An explicit request named this live group (even one that changes nothing, e.g. for a subgroup hidden under a
    // collapsed group): initial expansion never applies to it afterwards.
    void RecordExplicitGroupRequest(winrt::hstring const& groupIdentity) { m_seenGroupIdentities.insert(groupIdentity); }
    // An ExpandGroup/CollapseGroup or ExpandAllGroups/CollapseAllGroups posted to a later turn that has not run yet. Until
    // it runs, a group it names whose header is first shown takes an initial expansion entry only when the entry agrees
    // with it (with the first of them, when several name the group: it runs first), so the entry never puts the group in a
    // state the request then reverses. It names a group as the request does when it runs, in the rows current then.
    struct PendingGroupRequest
    {
        enum class Target
        {
            // A key, or a group object that is not an ICollectionViewGroup: the group whose object it is while that is a
            // group of the rows, else the group the key names in each build.
            Key,
            // An ICollectionViewGroup (or the group object of a TableViewGroupInfo without a key path): only the group whose
            // object it is.
            GroupObject,
            // A TableViewGroupInfo's key path.
            GroupIdentity,
            // ExpandAllGroups/CollapseAllGroups: every group.
            AllGroups,
        };

        PendingGroupRequest(ITrackerHandleManager const* owner, uint64_t id, Target names, bool isExpanded,
            winrt::IInspectable const& object, winrt::hstring identity, bool identityFromKeyProperty) :
            Id(id), Names(names), IsExpanded(isExpanded), Object(owner, object), Identity(std::move(identity)),
            IdentityFromKeyProperty(identityFromKeyProperty)
        {
        }

        uint64_t Id{ 0 };
        Target Names{ Target::Key };
        bool IsExpanded{ false };
        // The key or group object, kept alive: an identity or address taken from it names it only while it lives.
        tracker_ref<winrt::IInspectable> Object;
        // A TableViewGroupInfo's identity, or a key's identity when reading it runs no app code.
        winrt::hstring Identity;
        // The key's identity is read through its Key property (app code): each build that could apply an entry reads it
        // again, as the request reads it when it runs.
        bool IdentityFromKeyProperty{ false };
    };
    // The owner adds a request when it posts it, removes it when it runs and drops the requests a bulk request supersedes.
    // Shared with every flattener the owner creates, so the rows of an ItemsSource set before a request runs (it runs
    // against them) honor it too.
    struct PendingGroupRequests
    {
        // In the order made.
        std::vector<PendingGroupRequest> Requests;
        // Bumped by the owner on every change, so an adoption can tell the requests changed after its rows were built.
        uint64_t Version{ 0 };
    };
    void SetPendingGroupRequests(std::shared_ptr<PendingGroupRequests const> requests) { m_pendingGroupRequests = std::move(requests); }
    // True when IdentityForKey runs app code for this key: it reads the key's Key property.
    static bool KeyIdentityRunsAppCode(winrt::IInspectable const& key);
    // The owner shows these rows from now on. Until then each build is private (Start can build more than once, when
    // app code replaces the view's groups): it applies the current entries again and shows no header yet. The rows are
    // built again (privately) if the entries or the pending requests changed since the last build; its initial states and
    // headers are committed.
    void PublishRows();
    bool RowsPublished() const noexcept { return m_rowsPublished; }

    // --- Group headers (grouped rows) ---

    winrt::ItemsSourceView GroupedRows() const noexcept { return m_groupRowsView.get(); }
    // Keyed by group identity (GroupedEntry::Identity).
    bool IsGroupExpanded(winrt::hstring const& groupIdentity) const;
    void SetGroupExpanded(winrt::hstring const& groupIdentity, bool isExpanded);
    // Move the baseline, so groups that do not exist yet arrive in that state too.
    void ExpandAllGroups();
    void CollapseAllGroups();
    // The groups the grouped rows were last built from, in display order.
    std::vector<GroupInfo> LiveGroups() const;
    std::optional<GroupInfo> TryGetLiveGroup(winrt::hstring const& groupIdentity) const;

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
    // A ViewGroup as m_groups keeps it: through tracker references.
    struct StoredViewGroup
    {
        StoredViewGroup(ITrackerHandleManager const* owner, ViewGroup const& group);
        ViewGroup Load() const;

        winrt::hstring Identity;
        winrt::hstring KeyIdentity;
        tracker_ref<winrt::IInspectable> Key;
        tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> Items;
        std::vector<tracker_ref<winrt::IInspectable>> Snapshot;
        tracker_ref<winrt::IInspectable> Object;
        tracker_ref<winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup> Inner;
    };
    void StoreGroups(std::vector<ViewGroup> const& groups);
    std::vector<ViewGroup> LoadGroups() const;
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
    // Recomputes m_seenGroupIdentities for the groups of this build (slices) from those of the previous one
    // (m_liveGroups, not replaced yet). Runs no app code.
    void UpdateGroupHistory(std::vector<GroupSlice> const& slices);
    // Entries are set and no bulk expansion was requested.
    bool CanApplyInitialGroupExpansion() const noexcept;
    // A pending request's key identity as read for one build, with the object it is taken from, kept alive while the
    // build compares it.
    struct PendingKeyIdentity
    {
        uint64_t Id{ 0 };
        winrt::hstring Identity;
        winrt::IInspectable IdentityObject{ nullptr };
    };
    // Reads the identities of the pending requests' keys that are read through their Key properties (app code), when an
    // entry could apply. readVersion: the version of the requests they cover (a request a Key getter adds in the last pass
    // is not read, and PublishRows builds the rows again for it).
    std::vector<PendingKeyIdentity> ReadPendingGroupKeyIdentities(uint64_t& readVersion) const;
    // The initial expansion of each slice whose header was never shown, matching keys over all the slices as
    // TryResolveGroupForKey does; empty when none applies.
    std::vector<std::optional<bool>> InitialGroupExpansionFor(
        std::vector<GroupSlice> const& slices, std::vector<PendingKeyIdentity> const& pendingKeyIdentities);
    void SetAllGroupsExpanded(bool isExpanded);
    void OnGroupExpansionChanged(ShapingHelpers::RowExpansionModel::Change const& change);
    // Splices one group's rows in or out; false when the rows are not shaped as expected (Rebuild then).
    bool TryApplyGroupExpansionSplice(winrt::hstring const& intentKey, bool expand);
    void UnsubscribeFromGroupItems();
    static winrt::hstring GroupIntentKey(winrt::hstring const& groupIdentity);

    // Tracker references, so the GC sees the edges into the view, its groups, their keys and the rows: a view whose
    // Filter captures the page that holds the table, or a group whose key is that page, must not keep them alive. Their
    // handles belong to the owner, which each callback of the view pins.
    ITrackerHandleManager const* m_trackerOwner;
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
    std::function<void(std::vector<winrt::hstring> const&)> m_groupsReassigned{};

    // The view's CollectionGroups; null when the view is not grouped.
    tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> m_viewGroups;
    winrt::event_token m_viewGroupsChangedToken{};
    // Replaced while app code runs (a group VectorChanged reread): loops that call app code iterate a copy.
    std::vector<StoredViewGroup> m_groups;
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
    // A TrackedRowsVector.
    tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> m_groupRows;
    tracker_ref<winrt::ItemsSourceView> m_groupRowsView;
    // Keyed by group identity, so it survives a view that recreates its groups.
    ShapingHelpers::RowExpansionModel m_groupExpansion;
    // A GroupInfo as m_liveGroups keeps it: through tracker references.
    struct StoredGroupInfo
    {
        StoredGroupInfo(ITrackerHandleManager const* owner, GroupInfo const& group);
        GroupInfo Load() const;

        winrt::hstring Identity;
        tracker_ref<winrt::IInspectable> Key;
        winrt::hstring KeyIdentity;
        int32_t Level{ 0 };
        tracker_ref<winrt::IInspectable> Group;
        tracker_ref<winrt::IInspectable> InnerGroup;
    };
    std::vector<StoredGroupInfo> m_liveGroups;
    // The grouped rows hold subgroup headers, so one group's rows are not a single span.
    bool m_hasSubgroupRows{ false };
    struct GroupItemsSubscription
    {
        tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> Items;
        winrt::event_token Token{};
    };
    std::vector<GroupItemsSubscription> m_groupItemsSubscriptions;
    void SubscribeToGroupItems(winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& items);
    static void RevokeGroupItemsSubscriptions(std::vector<GroupItemsSubscription>& subscriptions) noexcept;
    // A change raised synchronously inside ReplaceAll is remembered and run once after unwind.
    bool m_groupRowsInFlight{ false };
    bool m_groupRowsPending{ false };
    bool m_groupRowsProfiled{ false };

    // Initial expansion by key identity (strings only: the owner keeps the keys), shared with the owner.
    std::shared_ptr<InitialGroupExpansionEntries const> m_initialGroupExpansion;
    // The groups whose header the published rows have shown, or that were requested explicitly. A group keeps its own
    // history while it stays in the rows, also when it moves to another identity (one of several groups with a key,
    // after an earlier one left) or the view re-creates its group object; a group that takes an identity from another
    // group does not. A group that left keeps it only when its key path has no object key and no key shared by a
    // sibling, so it is not appearing for the first time when it comes back: an object key's address, or a shared key's
    // slot, can name another group by then. A subgroup hidden under a collapsed group is not in it until its header is
    // shown.
    std::unordered_set<winrt::hstring> m_seenGroupIdentities;
    // ExpandAllGroups/CollapseAllGroups was requested: initial expansion no longer applies.
    bool m_bulkExpansionRequested{ false };
    // A bulk state requested before PublishRows while the rows were not grouped: the grouped rows start in it.
    std::optional<bool> m_stagedBulkExpansion;
    // PublishRows was called. Before it, the last build's initial states (not in m_groupExpansion), shown headers and the
    // versions of the entries and the pending requests it read.
    bool m_rowsPublished{ false };
    std::vector<std::pair<winrt::hstring, bool>> m_privateInitialStates;
    std::vector<winrt::hstring> m_privateShownGroups;
    uint64_t m_privateBuildVersion{ 0 };
    uint64_t m_privatePendingVersion{ 0 };
    // PublishRows builds the rows again at most this many times: app code each build runs can change the entries again.
    static constexpr int c_maxPublishRebuilds = 3;

    // Requests posted out of layout and not run yet, shared with the owner.
    std::shared_ptr<PendingGroupRequests const> m_pendingGroupRequests;
};
