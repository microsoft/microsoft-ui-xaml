// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include <Vector.h>
#include <indexed_list.h>
#include "TreeViewNode.h"

using TreeNodeSelectionState = TreeViewNode::TreeNodeSelectionState;
using ViewModelVectorOptions = VectorOptionsFromFlag<winrt::IInspectable, MakeVectorParam<VectorFlag::Observable, VectorFlag::DependencyObjectBase>()>;

class ViewModel :
    public ReferenceTracker<
        ViewModel,
        reference_tracker_implements_t<typename ViewModelVectorOptions::VectorType>::type,
            typename ViewModelVectorOptions::IterableType,
            typename ViewModelVectorOptions::ObservableVectorType>,
    public ViewModelVectorOptions::IVectorOwner
{
    // The rows of the flat list. Each row keeps the COM identity of its item, so that IndexOf finds a row through the
    // index of m_items instead of comparing the item with every row.
    struct FlatListItem
    {
        tracker_ref<winrt::IInspectable> item;
        const void* identity;
    };

    struct FlatListItemIdentity
    {
        const void* operator()(const FlatListItem& row) const noexcept { return row.identity; }
    };

    // Declared before Implement_Vector_External, so that the rows are destroyed after its VectorChanged event source.
    containers::indexed_list<FlatListItem, FlatListItemIdentity> m_items;

    Implement_IObservable(ViewModelVectorOptions)
    Implement_Vector_External(ViewModelVectorOptions)
    Implement_IIterator(ViewModelVectorOptions)

public:
    ViewModel();
    ~ViewModel();

    void ExpandNode(const winrt::TreeViewNode& value);
    void CollapseNode(const winrt::TreeViewNode& value);
    winrt::event_token NodeExpanding(const winrt::TypedEventHandler<winrt::TreeViewNode, winrt::IInspectable>& handler);
    void NodeExpanding(const winrt::event_token token);
    winrt::event_token NodeCollapsed(const winrt::TypedEventHandler<winrt::TreeViewNode, winrt::IInspectable>& handler);
    void NodeCollapsed(const winrt::event_token token);
    void SelectAll();
    void SelectSingleItem(winrt::IInspectable const& item);
    void SelectNode(const winrt::TreeViewNode& node, bool isSelected);
    void SelectByIndex(int index, TreeNodeSelectionState const& state);
    winrt::TreeViewNode GetNodeAt(uint32_t index);
    bool IndexOfNode(winrt::TreeViewNode const& targetNode, uint32_t& index);
    void IsContentMode(const bool value);
    bool IsContentMode();

public:

    // IVector functions
    uint32_t Size();
    winrt::IInspectable GetAt(uint32_t index);
    bool IndexOf(winrt::IInspectable const& value, uint32_t& index);
    uint32_t GetMany(uint32_t const startIndex, winrt::array_view<winrt::IInspectable> values);
    winrt::IVectorView<winrt::IInspectable> ViewModel::GetView();
    void SetAt(uint32_t index, winrt::IInspectable const& value);
    void InsertAt(uint32_t index, winrt::IInspectable const& value);
    void RemoveAt(uint32_t index);
    void Append(winrt::IInspectable const& value);
    void RemoveAtEnd();
    void Clear();
    void ReplaceAll(winrt::array_view<winrt::IInspectable const> items);

public:
    void TreeViewNodeVectorChanged(const winrt::TreeViewNode& sender, const winrt::IInspectable& args);
    void SelectedNodeChildrenChanged(const winrt::TreeViewNode& sender, const winrt::IInspectable& args);
    void TreeViewNodePropertyChanged(winrt::TreeViewNode const& sender, winrt::IDependencyPropertyChangedEventArgs const& args);
    void TreeViewNodeIsExpandedPropertyChanged(winrt::TreeViewNode const& sender, winrt::IDependencyPropertyChangedEventArgs const& args);
    void TreeViewNodeHasChildrenPropertyChanged(winrt::TreeViewNode const& sender, winrt::IDependencyPropertyChangedEventArgs const& args);

    // Helper functions
    void PrepareView(winrt::TreeViewNode const& originNode);
    void SetOwners(winrt::TreeViewList const& owningList, winrt::TreeView const& owningTreeView);
    bool IsInSingleSelectionMode();
    bool IsNodeSelected(winrt::TreeViewNode const& targetNode);
    TreeNodeSelectionState NodeSelectionState(winrt::TreeViewNode const& targetNode);
    void UpdateSelection(winrt::TreeViewNode const& selectNode, TreeNodeSelectionState const& selectionState);
    void UpdateParentSelectionAfterChildrenEdit(winrt::TreeViewNode const& parentNode);
    winrt::IVector<winrt::TreeViewNode> GetSelectedNodes();
    winrt::IVector<winrt::IInspectable> GetSelectedItems();
    void TrackItemSelected(winrt::IInspectable item);
    void TrackItemUnselected(winrt::IInspectable item);
    void NotifyContainerOfSelectionChange(winrt::TreeViewNode const& targetNode, TreeNodeSelectionState const& selectionState);

    winrt::TreeViewNode GetAssociatedNode(winrt::IInspectable item);
    winrt::IInspectable ItemFromNode(winrt::TreeViewNode const& node);
    winrt::TreeViewNode NodeFromItem(winrt::IInspectable const& item);
    winrt::TreeViewNode OriginNode() const { return m_originNode.safe_get(); }
    uint64_t SelectionMutationVersion() const { return m_selectionMutationVersion; }
    uint64_t IncrementSelectionMutationVersion() { return ++m_selectionMutationVersion; }
    bool IsInSelectionVectorNotification() const { return m_selectionVectorNotificationDepth > 0; }
    void EnterSelectionVectorNotification() { ++m_selectionVectorNotificationDepth; }
    void ExitSelectionVectorNotification() { --m_selectionVectorNotificationDepth; }
    void SetPendingInsertedItemFromSelectedItems(winrt::IInspectable const& item) { m_pendingInsertedItemFromSelectedItems = item; }
    bool ConsumePendingInsertedItemFromSelectedItems(winrt::TreeViewNode const& node);
    void SetPendingRemovedItemFromSelectedItems(winrt::IInspectable const& item) { m_pendingRemovedItemFromSelectedItems = item; }
    bool ConsumePendingRemovedItemFromSelectedItems(winrt::TreeViewNode const& node);

private:
    tracker_ref<winrt::IVector<winrt::TreeViewNode>> m_selectedNodes{ this };
    event_source<winrt::TypedEventHandler<winrt::TreeViewNode, winrt::IInspectable>> m_nodeExpandingEventSource{ this };
    event_source<winrt::TypedEventHandler<winrt::TreeViewNode, winrt::IInspectable>> m_nodeCollapsedEventSource{ this };
    containers::indexed_list<winrt::event_token> m_collectionChangedEventTokenVector;
    std::vector<winrt::event_token> m_selectedNodeChildrenChangedEventTokenVector;
    containers::indexed_list<winrt::event_token> m_IsExpandedChangedEventTokenVector;
    winrt::event_token m_rootNodeChildrenChangedEventToken;
    winrt::weak_ref<winrt::TreeViewList> m_TreeViewList{ nullptr };
    winrt::weak_ref<winrt::TreeView> m_TreeView{ nullptr };
    tracker_ref<winrt::TreeViewNode> m_originNode{ this };
    bool m_isContentMode{ false };
    bool m_isInSingleSelectionMode{ true };
    tracker_ref<winrt::IVector<winrt::IInspectable>> m_selectedItems{ this };
    std::vector<winrt::weak_ref<winrt::IInspectable>> m_addedSelectedItems;
    std::vector<winrt::IInspectable> m_removedSelectedItems;
    uint32_t m_selectionTrackingCounter{ 0 };
    uint64_t m_selectionMutationVersion{ 0 };
    uint32_t m_selectionVectorNotificationDepth{ 0 };
    winrt::IInspectable m_pendingInsertedItemFromSelectedItems{ nullptr };
    winrt::IInspectable m_pendingRemovedItemFromSelectedItems{ nullptr };

    // Methods
    FlatListItem MakeFlatListItem(winrt::IInspectable const& value);
    winrt::IInspectable ItemAt(uint32_t index, bool useSafeGet = false);
    bool IndexOfItem(winrt::IInspectable const& value, uint32_t& index);
    void RaiseVectorChanged(winrt::CollectionChange change, uint32_t index);
    winrt::TreeViewNode GetVisibleNodeWithContent(winrt::IInspectable const& item);
    winrt::TreeViewNode GetRemovedChildTreeViewNodeByIndex(winrt::TreeViewNode const& node, unsigned int childIndex);
    unsigned int GetInsertedChildIndexInFlatTree(winrt::TreeViewNode const& parentNode, unsigned int childIndex);
    int CountDescendants(const winrt::TreeViewNode& value);
    void AddNodeToView(const winrt::TreeViewNode& value, unsigned int index);
    int AddNodeDescendantsToView(const winrt::TreeViewNode& value, unsigned int index, int offset);
    void RemoveNodeAndDescendantsFromView(const winrt::TreeViewNode& value);
    void RemoveNodesAndDescendentsWithFlatIndexRange(unsigned int startIndex, unsigned int stopIndex);
    int GetNextIndexInFlatTree(winrt::TreeViewNode const& indexNode);
    unsigned int IndexOfNextSibling(winrt::TreeViewNode const& childNode);
    unsigned int GetExpandedDescendantCount(winrt::TreeViewNode const& parentNode);
    void UpdateNodeSelection(winrt::TreeViewNode const& selectNode, TreeNodeSelectionState const& selectionState);
    void UpdateSelectionStateOfDescendants(winrt::TreeViewNode const& targetNode, TreeNodeSelectionState const& selectionState);
    void UpdateSelectionStateOfAncestors(winrt::TreeViewNode const& targetNode);
    TreeNodeSelectionState SelectionStateBasedOnChildren(winrt::TreeViewNode const& node);
    void UpdateParentSelectionOnChildrenChanged(winrt::TreeViewNode const& parentNode, winrt::CollectionChange const& collectionChange, unsigned int index);
    void UpdateParentSelectionFromChildren(winrt::TreeViewNode const& parentNode, TreeNodeSelectionState const& previousState);
    bool IsInTree(winrt::TreeViewNode const& node);
    void RemoveDetachedSelectedNodes();
    void ClearEventTokenVectors();
    void BeginSelectionChanges();
    void EndSelectionChanges();
};

// Replacing or moving children (TreeViewNodeVector::SetAt and ReplaceAll, a content-mode Replace, a keyboard reorder)
// removes and inserts several children. In between, a parent can look fully selected, and the children inserted then
// would inherit that selection. While a scope is open, the ViewModel defers updating the multi-select state of such
// parents until the outermost scope completes.
class TreeViewChildrenEditScope
{
public:
    TreeViewChildrenEditScope() noexcept { ++s_depth; }
    ~TreeViewChildrenEditScope();

    TreeViewChildrenEditScope(TreeViewChildrenEditScope const&) = delete;
    TreeViewChildrenEditScope& operator=(TreeViewChildrenEditScope const&) = delete;

    // Ends the edit. Completing the outermost scope updates the deferred parents.
    void Complete();

    static bool IsOpen() noexcept { return s_depth > 0; }
    static void DeferParentSelectionUpdate(ViewModel& viewModel, winrt::TreeViewNode const& parentNode);

private:
    bool m_isCompleted{ false };

    static thread_local unsigned int s_depth;
    static thread_local std::vector<std::pair<winrt::weak_ref<ViewModel>, winrt::TreeViewNode>> s_deferredParents;
};


// Need to update node selection states on UI before vector changes.
// Listen on vector change events don't solve the problem because the event already happened when the event handler gets called.
// i.e. the node is already gone when we get to ItemRemoved callback.
#pragma region SelectedTreeNodeVector

typedef typename VectorOptionsFromFlag<winrt::TreeViewNode, MakeVectorParam<VectorFlag::Observable, VectorFlag::DependencyObjectBase>()> SelectedTreeNodeVectorOptions;

class SelectedTreeNodeVector :
    public ReferenceTracker<
        SelectedTreeNodeVector,
        reference_tracker_implements_t<typename SelectedTreeNodeVectorOptions::VectorType>::type,
        typename TreeViewNodeVectorOptions::IterableType,
        typename TreeViewNodeVectorOptions::ObservableVectorType>,
    public TreeViewNodeVectorOptions::IVectorOwner
{
    Implement_Vector_Read(SelectedTreeNodeVectorOptions)

private:
    winrt::weak_ref<ViewModel> m_viewModel{ nullptr };

    void UpdateSelection(winrt::TreeViewNode const& node, TreeNodeSelectionState state);

public:
    void SetViewModel(ViewModel& viewModel);
    void Append(winrt::TreeViewNode const& node);
    void InsertAt(unsigned int index, winrt::TreeViewNode const& node);
    void SetAt(unsigned int index, winrt::TreeViewNode const& node);
    void RemoveAt(unsigned int index);
    void RemoveAtEnd();
    void ReplaceAll(winrt::array_view<winrt::TreeViewNode const> nodes);
    void Clear();
    bool Contains(winrt::TreeViewNode const& node);

    std::function<bool(winrt::TreeViewNode const& value, uint32_t& index)> GetCustomIndexOfFunction() override { return [this](winrt::TreeViewNode const& value, uint32_t& index) { return IndexOf_OptimizedForRemove(value, index); }; }
    bool IndexOf_OptimizedForRemove(winrt::TreeViewNode const& node, uint32_t& index);

    // Default write methods will trigger TreeView visual updates.
    // If you want to update vector content without notifying TreeViewNodes, use "core" version of the methods.
    void InsertAtCore_NoContainsCheck(unsigned int index, winrt::TreeViewNode const& node);
    void RemoveAtCore(unsigned int index);
};

#pragma endregion

// Similar to SelectedNodesVector above, we need to make decisions before the item is inserted or removed.
// we can't use vector change events because the event already happened when event hander gets called.
#pragma region SelectedItemsVector

typedef typename VectorOptionsFromFlag<winrt::IInspectable, MakeVectorParam<VectorFlag::Observable, VectorFlag::DependencyObjectBase>()> SelectedItemsVectorOptions;

class SelectedItemsVector :
    public ReferenceTracker<
    SelectedItemsVector,
    reference_tracker_implements_t<typename SelectedItemsVectorOptions::VectorType>::type,
    typename SelectedItemsVectorOptions::IterableType,
    typename SelectedItemsVectorOptions::ObservableVectorType>,
    public SelectedItemsVectorOptions::IVectorOwner
{
    Implement_Vector_Read(SelectedItemsVectorOptions)

private:
    winrt::weak_ref<ViewModel> m_viewModel{ nullptr };

public:
    void SetViewModel(ViewModel& viewModel);
    void Append(winrt::IInspectable const& item);
    void InsertAt(unsigned int index, winrt::IInspectable const& item);
    void InsertAt_NoContainsCheck(unsigned int index, winrt::IInspectable const& item, bool syncSelectedNodes = true);
    void SetAt(unsigned int index, winrt::IInspectable const& item);
    void RemoveAt(unsigned int index);
    void RemoveAtCore(unsigned int index, bool syncSelectedNodes);
    void RemoveAtEnd();
    void ReplaceAll(winrt::array_view<winrt::IInspectable const> items);
    void Clear();
    bool Contains(winrt::IInspectable const& item);

    std::function<bool(winrt::IInspectable const& value, uint32_t& index)> GetCustomIndexOfFunction() override { return [this](winrt::IInspectable const& value, uint32_t& index) { return IndexOf_OptimizedForRemove(value, index); }; }
    bool IndexOf_OptimizedForRemove(winrt::IInspectable const& node, uint32_t& index);
};

#pragma endregion
