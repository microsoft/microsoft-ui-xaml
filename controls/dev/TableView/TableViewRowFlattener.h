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

// ICollectionViewNodeBatch: the framework view's node lists read in bulk (private, from microsoft.ui.xaml-com.vcxproj).
#include "microsoft.ui.xaml.collectionviewnodebatch-private.h"

// Lays the ICollectionView TableView displays out as the flat row list its ItemsRepeater realizes (WPF:
// ItemContainerGenerator). Never sorts, filters or groups: the view does. Rows are flat (the view itself), grouped
// (a GroupedEntry header plus the data rows of each of the view's CollectionGroups) or a tree (the view's nodes,
// ICollectionViewHierarchy.CollectionNodes, each expanded node followed by its children).
// Group and node expansion state is this control's, never the view's: one view can feed several controls.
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

    // The view's items, and the data rows shown before expansion (every kept node of a tree).
    uint32_t SourceRowCount() const;
    uint32_t DataRowCount() const;

    // True when the rows are the view's tree.
    bool HasHierarchy() const noexcept { return m_kind == Kind::Tree; }

    // Raised after the rows were rebuilt: a different ItemsSourceView or row-metadata provider, or a
    // group set rebuilt in place.
    void SetRowsChangedHandler(std::function<void()> handler) { m_rowsChanged = std::move(handler); }
    // Raised while the grouped rows are rebuilt, before they change, with the identities a group object moved between:
    // the one it had and the one it takes (one of several groups with a key, after an earlier one left).
    void SetGroupsReassignedHandler(std::function<void(std::vector<winrt::hstring> const&)> handler) { m_groupsReassigned = std::move(handler); }
    // Raised when tree rows' metadata (sibling position, child count) changed while the rows themselves did not.
    void SetRowMetadataChangedHandler(std::function<void()> handler) { m_rowMetadataChanged = std::move(handler); }

    // A row's identity: the item's COM identity, unique among live objects.
    static winrt::hstring ObjectIdentity(winrt::IInspectable const& item);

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

    // --- Tree nodes (tree rows) ---

    winrt::ItemsSourceView TreeRows() const noexcept { return m_treeRowsView.get(); }

    // Its item, node and Children list are tracker references (as StoredViewGroup's), owned by the flattener's owner: an
    // item, node or list that refers back to the page holding the table must not keep it alive.
    struct NodeRow
    {
        explicit NodeRow(ITrackerHandleManager const* owner) : Item(owner), Node(owner), Children(owner) {}

        tracker_ref<winrt::IInspectable> Item;
        winrt::hstring NodeKey;
        // Of NodeKey (HashNodeKey), so a scan for a key reads no other row's key.
        size_t NodeKeyHash{ 0 };
        // Node key of the parent row; empty for roots.
        winrt::hstring ParentKey;
        // 0-based (roots render flush); TableViewRowInfo::Level is Depth + 1.
        int32_t Depth{ 0 };
        // 1-based position in the sibling set and its size.
        int32_t SiblingIndex{ 0 };
        int32_t SiblingCount{ 0 };
        bool HasChildren{ false };
        bool IsExpanded{ false };
        // Kept only because a descendant passes the view's filter.
        bool IsFilterContext{ false };
        // Null for a framework view's row read in bulk (ICollectionViewNodeBatch) unless it has or shows children or has no key.
        tracker_ref<winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode> Node;
        // The node's PropertyChanged (HasChildren, IsFilterContext), followed while the row exists.
        winrt::event_token NodeToken{};
        // The node's Children, read and followed only while the row is expanded.
        tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> Children;
        winrt::event_token ChildrenToken{};
        // The framework view's Children (ICollectionViewNodeBatch): HasChildren of the child rows.
        EventRegistrationToken RowsToken{};
    };

    // Index into TreeRows.
    NodeRow const* TryGetNodeRow(int32_t index) const;
    bool TryGetIndexForNodeKey(winrt::hstring const& nodeKey, int32_t& index) const;

    // Addressed by node key ("node:" + the node's Key). On a context row, moves only the filter overlay, never
    // intent.
    bool IsNodeExpanded(winrt::hstring const& nodeKey) const;
    void SetNodeExpanded(winrt::hstring const& nodeKey, bool isExpanded, bool isFilterContext = false);
    void ExpandAllNodes();
    void CollapseAllNodes();
    bool TryCollapseAllInPlace();
    void ExpandSubtree(winrt::hstring const& nodeKey);
    // TableView.ExpandRow / CollapseRow: the item's node; expanding also expands its ancestors. False when the item
    // has no node.
    bool SetItemExpanded(winrt::IInspectable const& item, bool isExpanded);
    // The row identity (node key) of the item's node; empty when the item has no node.
    winrt::hstring TryGetIdentityForItem(winrt::IInspectable const& item) const;

    // Positive prefix test, so a stale or foreign key cannot become node intent.
    static bool IsNodeKey(winrt::hstring const& key);

private:
    enum class Kind { None, Flat, Grouped, Tree };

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

    // --- Tree rows ---

    // Follows the view's CollectionNodes object; true when it changed.
    bool AttachViewNodesNow();
    struct NodeRowsHandler;
    // isDestroying: only unsubscribes; no new row list.
    void DetachTreeRows(bool isDestroying = false);
    void RebuildTreeRows();
    // False when a row could not subscribe to its node or Children list (app code threw); the rows are applied anyway.
    bool ApplyTreeRows(std::vector<winrt::IInspectable>&& items, std::vector<NodeRow>&& rows);
    // Appends the rows of the nodes in a list and, under each expanded node, its children; explicit stack.
    void EmitNodeRows(
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& list,
        uint32_t begin,
        uint32_t end,
        winrt::hstring const& parentKey,
        int32_t depth,
        std::vector<winrt::IInspectable>& items,
        std::vector<NodeRow>& rows);
    NodeRow MakeNodeRow(winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode const& node, winrt::hstring const& parentKey, int32_t depth, int32_t siblingIndex, int32_t siblingCount);
    // A row of a framework view's list, from its bulk data (whose references it takes).
    NodeRow MakeNodeRow(
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& list,
        uint32_t index,
        CollectionViewNodeInfo& data,
        winrt::hstring const& parentKey,
        int32_t depth,
        int32_t siblingCount);
    winrt::hstring NodeKeyFor(winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode const& node, winrt::IInspectable const& item = nullptr) const;
    static size_t HashNodeKey(winrt::hstring const& nodeKey) noexcept;
    // The key of a row read in bulk (item: its item).
    static winrt::hstring NodeKeyFor(CollectionViewNodeInfo const& data, winrt::IInspectable const& item);
    bool EffectiveExpanded(winrt::hstring const& nodeKey, bool hasChildren, bool isContext) const;
    // An object key or a key-less node's item is keyed by its address, which a new object can reuse once it is freed. The
    // intent for such a key is kept with a weak reference to the object it was recorded for, and ignored (then dropped)
    // once that object is gone.
    static bool IsAddressKey(winrt::hstring const& nodeKey);
    static winrt::IInspectable AddressKeyOwner(winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode const& node);
    winrt::IInspectable AddressKeyOwner(NodeRow const& row) const;
    void RememberAddressKeyOwner(winrt::hstring const& nodeKey, winrt::IInspectable const& owner);
    bool IsStaleAddressKey(winrt::hstring const& nodeKey) const;
    void PruneStaleAddressKeys();
    void SubscribeToNode(NodeRow& row);
    void SubscribeToChildren(NodeRow& row);
    // Both of a row's subscriptions.
    void UnsubscribeFromChildren(NodeRow& row);
    // A node's HasChildren or IsFilterContext changed (its PropertyChanged).
    void OnNodeStateChanged(winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode const& node);
    // A framework view's list (cookie: its ABI pointer) reported that the node at index changed HasChildren.
    void OnNodeRowHasChildrenChanged(uint64_t cookie, uint32_t index);
    // Applies a row's new HasChildren and IsFilterContext (OnNodeStateChanged, OnNodeRowHasChildrenChanged).
    void ApplyNodeState(int32_t row, bool hasChildren, bool isFilterContext);
    // False when the list does not take the handler (StopNodeRows then).
    bool AddRowsHandler(winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& list, EventRegistrationToken& token);
    static void RemoveRowsHandler(winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& list, EventRegistrationToken& token) noexcept;
    void StopNodeRows();
    void OnNodeListChanged(
        bool isRoots,
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& list,
        winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args);
    bool TryApplyNodeListChange(
        bool isRoots,
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& list,
        winrt::Windows::Foundation::Collections::CollectionChange change,
        uint32_t index);
    void OnViewItemsChanged(winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args);
    void OnViewItemChanged(uint32_t index);
    // The rows no longer follow the view: rebuilt at the end of the view's change, or on the next turn.
    void QueueTreeRowsRebuild();
    bool TryGetIndexForNode(winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode const& node, int32_t& index) const;
    // The row whose Children list this is (its IObservableVector ABI pointer).
    bool TryGetIndexForChildren(void* listAbi, int32_t& index) const;
    // The row of the sibling at siblingIndex under parentRow (-1: the roots), by position; -1 if none.
    int32_t FindSiblingRow(int32_t parentRow, int32_t siblingIndex) const;
    void OnNodeExpansionChanged(ShapingHelpers::RowExpansionModel::Change const& change);
    bool TryApplyNodeExpansionSplice(winrt::hstring const& nodeKey);
    // The row after a row's visible subtree.
    int32_t SubtreeEnd(int32_t row) const;
    // Renumbers the rows of one sibling list (roots when parentRow is -1) and the parent's child count.
    void RenumberSiblingRows(int32_t parentRow);
    void InsertTreeRows(int32_t index, std::vector<winrt::IInspectable> const& items, std::vector<NodeRow>&& rows);
    void RemoveTreeRows(int32_t index, int32_t count);
    void PublishTreeRows();
    void InvalidateNodeKeyIndex() noexcept;
    // False: scan the rows (the index is stale and a scan is cheaper than rebuilding it for one lookup).
    bool UseNodeKeyIndex() const;
    // The index of the first row that matches, or -1; counted against the scans UseNodeKeyIndex allows.
    template <typename Predicate>
    int32_t ScanRows(Predicate const& isMatch) const;
    void EnsureNodeKeyIndex() const;
    void RaiseRowMetadataChanged() const;
    void QueueForgetRemovedKeys();
    bool IsNodeInView(winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode const& node, winrt::hstring const& nodeKey) const;
    void KeepRemovedKeyOf(uint32_t viewIndex);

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
    std::function<void()> m_rowMetadataChanged{};

    // The view's CollectionGroups; null when the view is not grouped.
    tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> m_viewGroups;
    winrt::event_token m_viewGroupsChangedToken{};
    // Replaced while app code runs (a group VectorChanged reread): loops that call app code iterate a copy.
    std::vector<StoredViewGroup> m_groups;
    bool m_attachingViewGroups{ false };
    bool m_attachViewGroupsPending{ false };
    // A CollectionNodes change, deferred the same way (and while tree rows are spliced or CollectionNodes is read).
    bool m_attachViewNodesPending{ false };
    bool m_attachingViewNodes{ false };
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

    // The one handler of every row's node PropertyChanged (HasChildren, IsFilterContext).
    winrt::Microsoft::UI::Xaml::Data::PropertyChangedEventHandler m_nodePropertyChangedHandler{ nullptr };
    // The view's lists are the framework's (ICollectionViewNodeBatch): rows are read in bulk and follow HasChildren through
    // their lists, so a leaf row holds no node object and follows nothing. A row that holds its node follows its
    // IsFilterContext through PropertyChanged.
    bool m_hasNodeRows{ false };
    // CollectionNodes' ICollectionViewNodeBatch; null for an app's view.
    tracker_com_ref<ICollectionViewNodeBatch> m_viewNodeRows;
    winrt::com_ptr<ICollectionViewNodeBatchHandler> m_nodeRowsHandler{ nullptr };
    EventRegistrationToken m_viewNodeRowsToken{};
    tracker_ref<winrt::Microsoft::UI::Xaml::Data::ICollectionViewHierarchy> m_hierarchy;
    // The view's CollectionNodes; null while the view is flat.
    tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> m_viewNodes;
    winrt::event_token m_viewNodesChangedToken{};
    winrt::event_token m_viewItemsChangedToken{};
    bool m_treeRowsAttached{ false };
    // A TrackedRowsVector.
    tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>> m_treeRows;
    tracker_ref<winrt::ItemsSourceView> m_treeRowsView;
    // Index-aligned 1:1 with m_treeRows.
    std::vector<NodeRow> m_nodeRows;
    mutable std::unordered_map<winrt::hstring, int32_t> m_indexByNodeKey;
    // By node object (ICollectionViewNode ABI pointer); rebuilt with m_indexByNodeKey.
    mutable std::unordered_map<void*, int32_t> m_indexByNode;
    mutable std::unordered_map<void*, int32_t> m_indexByChildren;
    mutable bool m_indexByNodeKeyValid{ false };
    // Rows read by scans since the indexes went stale, and how many times every row they may read before an index pays.
    mutable size_t m_indexScannedRows{ 0 };
    static constexpr size_t c_indexScanPasses = 4;
    // Collapsed baseline, so the first build realizes only the roots.
    ShapingHelpers::RowExpansionModel m_nodeExpansion;
    // Context rows start expanded after a recompute. Bulk requests move this baseline too, including hidden nodes;
    // per-node exceptions stay separate from the unfiltered expansion intent.
    ShapingHelpers::RowExpansionModel m_filterExpansion;
    // The objects the intent and overlay entries of address keys (IsAddressKey) were recorded for.
    std::unordered_map<winrt::hstring, winrt::weak_ref<winrt::IInspectable>> m_addressKeyOwners;
    // Rows removed this turn, with the node each held: their intent is dropped at the turn's end unless they returned (a
    // live move is a remove and an insert) or the view still has their node under a collapsed row (a same-key reparent).
    // The node is held only until then.
    struct RemovedNodeKey
    {
        winrt::hstring Key;
        winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode Node{ nullptr };
    };
    std::vector<RemovedNodeKey> m_removedNodeKeys;
    bool m_forgetQueued{ false };
    // A change raised while the tree rows are being changed is remembered and applied as one rebuild after.
    bool m_treeRowsInFlight{ false };
    bool m_treeRowsPending{ false };
    bool m_treeRowsStale{ false };
    // A roots Reset (the view recomputed) arrived while the rows were being changed: the pending rebuild clears the
    // filter overlay, as the Reset itself would have.
    bool m_treeRootsResetPending{ false };
    bool m_treeRebuildQueued{ false };
    // A handler that changes the tree on every rebuild: after this many passes the next one waits a turn.
    static constexpr int c_maxTreeRebuildPasses = 8;
    // Consecutive rebuilds that could not read or follow every node (app code threw); each retries on the next turn,
    // up to c_maxTreeRebuildPasses.
    int m_treeRebuildFailures{ 0 };
};
