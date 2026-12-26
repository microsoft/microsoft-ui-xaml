// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TreeViewNode.h"
#include "TreeView.h"
#include "TreeViewList.h"
#include "TreeViewItem.h"
#include "TreeViewItemAutomationPeer.h"
#include "ViewModel.h"
#include "TreeViewNode.h"
#include "RuntimeProfiler.h"
#include "InspectingDataSource.h"

static constexpr auto c_listControlName = L"ListControl"sv;

TreeView::TreeView()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_TreeView);

    SetDefaultStyleKey(this);

    m_rootNode.set(winrt::TreeViewNode());
    auto pendingNodes = winrt::make<Vector<winrt::TreeViewNode, MakeVectorParam<VectorFlag::Observable>()>>();
    m_pendingSelectedNodes.set(pendingNodes);
    m_pendingSelectedNodesChangedRevoker = pendingNodes.as<winrt::IObservableVector<winrt::TreeViewNode>>().VectorChanged(
        winrt::auto_revoke, { this, &TreeView::OnPendingSelectedNodesChanged });

    auto pendingItems = winrt::make<Vector<winrt::IInspectable, MakeVectorParam<VectorFlag::Observable>()>>();
    m_pendingSelectedItems.set(pendingItems);
    m_pendingSelectedItemsChangedRevoker = pendingItems.as<winrt::IObservableVector<winrt::IInspectable>>().VectorChanged(
        winrt::auto_revoke, { this, &TreeView::OnPendingSelectedItemsChanged });
}

winrt::IVector<winrt::TreeViewNode> TreeView::RootNodes()
{
    return m_rootNode.get().Children();
}

const TreeViewList* TreeView::ListControl() const
{
    return winrt::get_self<TreeViewList>(m_listControl.get());
}

TreeViewList* TreeView::MutableListControl()
{
    return winrt::get_self<TreeViewList>(m_listControl.get());
}

winrt::IInspectable TreeView::ItemFromContainer(winrt::DependencyObject const& container)
{
    if (auto const listControl = ListControl())
    {
        return listControl->ItemFromContainer(container);
    }
    return nullptr;
}

winrt::DependencyObject TreeView::ContainerFromItem(winrt::IInspectable const& item)
{
    if (auto const listControl = ListControl())
    {
        return listControl->ContainerFromItem(item);
    }
    return nullptr;
}

winrt::TreeViewNode TreeView::NodeFromContainer(winrt::DependencyObject const& container) const
{
    if (auto const listControl = ListControl())
    {
        return listControl->NodeFromContainer(container);
    }
    return nullptr;
}

winrt::DependencyObject TreeView::ContainerFromNode(winrt::TreeViewNode const& node) const
{
    if (auto const listControl = ListControl())
    {
        return listControl->ContainerFromNode(node);
    }
    return nullptr;
}

void TreeView::SelectedNode(winrt::TreeViewNode const& node)
{
    if (ListControl())
    {
        ++m_pendingReplayGeneration;
        const auto selectedNodes = SelectedNodes();
        if (selectedNodes.Size() > 0)
        {
            selectedNodes.Clear();
        }
        if (node)
        {
            selectedNodes.Append(node);
        }
        return;
    }

    ClearPendingSelectionState();
    m_pendingSelectionOps.push_back({ PendingSelectionOpKind::DeselectAll, nullptr });
    if (node)
    {
        const bool wasUpdating = m_isUpdatingPendingVectors;
        m_isUpdatingPendingVectors = true;
        auto restore = gsl::finally([this, wasUpdating]() { m_isUpdatingPendingVectors = wasUpdating; });
        m_pendingSelectedNodes.get().Append(node);
        m_pendingSelectedNodesMirror.push_back(node);
        m_pendingSelectionOps.push_back({ PendingSelectionOpKind::SelectItem, node });
    }
}

winrt::TreeViewNode TreeView::SelectedNode()
{
    const auto nodes = SelectedNodes();
    return nodes.Size() > 0 ? nodes.GetAt(0) : nullptr;
}


winrt::IVector<winrt::TreeViewNode> TreeView::SelectedNodes()
{
    if (auto const listControl = ListControl())
    {
        if (const auto vm = listControl->ListViewModel())
        {
            return vm->GetSelectedNodes();
        }
    }
    
    // we'll treat the pending selected nodes as SelectedNodes value if we don't have a list control or a view model
    return m_pendingSelectedNodes.get();
}

winrt::IVector<winrt::IInspectable> TreeView::SelectedItems()
{
    if (const auto listControl = ListControl())
    {
        if (const auto viewModel = listControl->ListViewModel())
        {
            return viewModel->GetSelectedItems();
        }
    }

    return m_pendingSelectedItems.get();
}

void TreeView::UpdateSelection(winrt::TreeViewNode const& node, bool isSelected)
{
    if (const auto listControl = ListControl())
    {
        if (const auto viewModel = listControl->ListViewModel())
        {
            if (isSelected != viewModel->IsNodeSelected(node))
            {
                viewModel->SelectNode(node, isSelected);
            }
        }
    }
}

void TreeView::Expand(winrt::TreeViewNode const& value)
{
    const auto vm = ListControl()->ListViewModel();
    vm->ExpandNode(value);
}

void TreeView::Collapse(winrt::TreeViewNode const& value)
{
    const auto vm = ListControl()->ListViewModel();
    vm->CollapseNode(value);
}

template <typename T>
void TreeView::HandlePendingVectorChanged(winrt::IObservableVector<T> const& sender, winrt::IVectorChangedEventArgs const& args, std::vector<T>& mirror)
{
    if (m_isUpdatingPendingVectors) { return; }
    const auto index = args.Index();
    switch (args.CollectionChange())
    {
    case winrt::CollectionChange::ItemInserted:
    {
        const auto item = sender.GetAt(index);
        if (index <= mirror.size()) { mirror.insert(mirror.begin() + index, item); } else { mirror.push_back(item); }
        if (item) { m_pendingSelectionOps.push_back({ PendingSelectionOpKind::SelectItem, item }); }
        break;
    }
    case winrt::CollectionChange::ItemRemoved:
        if (index < mirror.size())
        {
            const auto removed = mirror[index];
            mirror.erase(mirror.begin() + index);
            if (removed) { m_pendingSelectionOps.push_back({ PendingSelectionOpKind::DeselectItem, removed }); }
        }
        break;
    case winrt::CollectionChange::ItemChanged:
    {
        const auto item = sender.GetAt(index);
        if (index < mirror.size())
        {
            const auto removed = mirror[index];
            mirror[index] = item;
            if (removed) { m_pendingSelectionOps.push_back({ PendingSelectionOpKind::DeselectItem, removed }); }
        }
        if (item) { m_pendingSelectionOps.push_back({ PendingSelectionOpKind::SelectItem, item }); }
        break;
    }
    case winrt::CollectionChange::Reset:
        for (auto const& removed : mirror) { if (removed) { m_pendingSelectionOps.push_back({ PendingSelectionOpKind::DeselectItem, removed }); } }
        mirror.clear();
        break;
    }
}

void TreeView::OnPendingSelectedNodesChanged(winrt::IObservableVector<winrt::TreeViewNode> const& sender, winrt::IVectorChangedEventArgs const& args)
{
    HandlePendingVectorChanged(sender, args, m_pendingSelectedNodesMirror);
}

void TreeView::OnPendingSelectedItemsChanged(winrt::IObservableVector<winrt::IInspectable> const& sender, winrt::IVectorChangedEventArgs const& args)
{
    HandlePendingVectorChanged(sender, args, m_pendingSelectedItemsMirror);
}

void TreeView::ClearPendingSelectionState()
{
    const bool wasUpdating = m_isUpdatingPendingVectors;
    m_isUpdatingPendingVectors = true;
    auto restore = gsl::finally([this, wasUpdating]() { m_isUpdatingPendingVectors = wasUpdating; });

    if (m_pendingSelectedNodes)
    {
        m_pendingSelectedNodes.get().Clear();
    }
    if (m_pendingSelectedItems)
    {
        m_pendingSelectedItems.get().Clear();
    }
    m_pendingSelectedNodesMirror.clear();
    m_pendingSelectedItemsMirror.clear();
    m_pendingSelectionOps.clear();
}

void TreeView::SelectAll()
{
    if (SelectionMode() != winrt::TreeViewSelectionMode::Multiple)
    {
        return;
    }

    if (const auto listControl = ListControl())
    {
        if (const auto vm = listControl->ListViewModel())
        {
            vm->SelectAll();
            return;
        }
    }

    m_pendingSelectionOps.push_back({ PendingSelectionOpKind::SelectAll, nullptr });
}

void TreeView::DeselectAll()
{
    if (const auto listControl = ListControl())
    {
        if (const auto vm = listControl->ListViewModel())
        {
            ++m_pendingReplayGeneration;
            vm->DeselectAll();
            return;
        }
    }

    ClearPendingSelectionState();
}

void TreeView::SelectItems(winrt::IIterable<winrt::IInspectable> const& items)
{
    if (!items || SelectionMode() == winrt::TreeViewSelectionMode::None)
    {
        return;
    }

    if (const auto listControl = ListControl())
    {
        if (const auto vm = listControl->ListViewModel())
        {
            vm->SelectItems(items);
            return;
        }
    }

    // Snapshot input before mutating pending selection collections (handles aliasing with SelectedItems/SelectedNodes).
    std::vector<winrt::IInspectable> snapshot;
    for (auto const& item : items)
    {
        if (item)
        {
            snapshot.push_back(item);
        }
    }

    if (snapshot.empty())
    {
        return;
    }

    const bool wasUpdating = m_isUpdatingPendingVectors;
    m_isUpdatingPendingVectors = true;
    auto restore = gsl::finally([this, wasUpdating]() { m_isUpdatingPendingVectors = wasUpdating; });

    if (SelectionMode() == winrt::TreeViewSelectionMode::Single)
    {
        const auto lastItem = snapshot.back();
        m_pendingSelectedNodes.get().Clear();
        m_pendingSelectedItems.get().Clear();
        m_pendingSelectedNodesMirror.clear();
        m_pendingSelectedItemsMirror.clear();
        m_pendingSelectionOps.clear();
        m_pendingSelectedItems.get().Append(lastItem);
        m_pendingSelectedItemsMirror.push_back(lastItem);
        m_pendingSelectionOps.push_back({ PendingSelectionOpKind::SelectItem, lastItem });
    }
    else
    {
        const auto pendingSelectedItems = m_pendingSelectedItems.get();
        for (auto const& item : snapshot)
        {
            uint32_t index = 0;
            if (!pendingSelectedItems.IndexOf(item, index))
            {
                pendingSelectedItems.Append(item);
                m_pendingSelectedItemsMirror.push_back(item);
            }
            m_pendingSelectionOps.push_back({ PendingSelectionOpKind::SelectItem, item });
        }
    }
}

void TreeView::DeselectItems(winrt::IIterable<winrt::IInspectable> const& items)
{
    if (!items)
    {
        return;
    }

    if (const auto listControl = ListControl())
    {
        if (const auto vm = listControl->ListViewModel())
        {
            vm->DeselectItems(items);
            return;
        }
    }

    // Snapshot input before mutating pending selection collections (handles aliasing with SelectedItems/SelectedNodes).
    std::vector<winrt::IInspectable> snapshot;
    for (auto const& item : items)
    {
        if (item)
        {
            snapshot.push_back(item);
        }
    }

    if (snapshot.empty())
    {
        return;
    }

    const bool wasUpdating = m_isUpdatingPendingVectors;
    m_isUpdatingPendingVectors = true;
    auto restore = gsl::finally([this, wasUpdating]() { m_isUpdatingPendingVectors = wasUpdating; });

    const auto pendingSelectedItems = m_pendingSelectedItems.get();
    const auto pendingSelectedNodes = m_pendingSelectedNodes.get();
    for (auto const& item : snapshot)
    {
        uint32_t index = 0;
        if (pendingSelectedItems.IndexOf(item, index))
        {
            pendingSelectedItems.RemoveAt(index);
            if (index < m_pendingSelectedItemsMirror.size())
            {
                m_pendingSelectedItemsMirror.erase(m_pendingSelectedItemsMirror.begin() + index);
            }
        }
        if (auto const node = item.try_as<winrt::TreeViewNode>())
        {
            if (pendingSelectedNodes.IndexOf(node, index))
            {
                pendingSelectedNodes.RemoveAt(index);
                if (index < m_pendingSelectedNodesMirror.size())
                {
                    m_pendingSelectedNodesMirror.erase(m_pendingSelectedNodesMirror.begin() + index);
                }
            }
        }
        m_pendingSelectionOps.push_back({ PendingSelectionOpKind::DeselectItem, item });
    }
}


void TreeView::OnItemClick(const winrt::IInspectable& /*sender*/, const winrt::Microsoft::UI::Xaml::Controls::ItemClickEventArgs& args)
{
    const auto itemInvokedArgs = winrt::make_self<TreeViewItemInvokedEventArgs>();
    itemInvokedArgs->InvokedItem(args.ClickedItem());
    m_itemInvokedEventSource(*this, *itemInvokedArgs);
}

void TreeView::OnContainerContentChanging(const winrt::IInspectable& sender, const winrt::Microsoft::UI::Xaml::Controls::ContainerContentChangingEventArgs& args)
{
    m_containerContentChangedSource(sender.as<winrt::ListView>(), args);
}

void TreeView::OnNodeExpanding(const winrt::TreeViewNode& sender, const winrt::IInspectable& /*args*/)
{
    const auto treeViewExpandingEventArgs = winrt::make_self<TreeViewExpandingEventArgs>();
    treeViewExpandingEventArgs->Node(sender);

    if (m_listControl)
    {
        if (const auto expandingTVI = ContainerFromNode(sender).try_as<winrt::TreeViewItem>())
        {
            //Update TVI properties
            if (!expandingTVI.IsExpanded())
            {
                expandingTVI.IsExpanded(true);
            }
            //Update TemplateSettings properties
            const auto templateSettings = winrt::get_self<TreeViewItemTemplateSettings>(expandingTVI.TreeViewItemTemplateSettings());
            templateSettings->ExpandedGlyphVisibility(winrt::Visibility::Visible);
            templateSettings->CollapsedGlyphVisibility(winrt::Visibility::Collapsed);
        }
        m_expandingEventSource(*this, *treeViewExpandingEventArgs);
    }
}

void TreeView::OnNodeCollapsed(const winrt::TreeViewNode& sender, const winrt::IInspectable& /*args*/)
{
    const auto treeViewCollapsedEventArgs = winrt::make_self<TreeViewCollapsedEventArgs>();
    treeViewCollapsedEventArgs->Node(sender);

    if (m_listControl)
    {
        if (const auto collapsedTVI = ContainerFromNode(sender).try_as<winrt::TreeViewItem>())
        {
            //Update TVI properties
            if (collapsedTVI.IsExpanded())
            {
                collapsedTVI.IsExpanded(false);
            }

            //Update TemplateSettings properties
            const auto templateSettings = winrt::get_self<TreeViewItemTemplateSettings>(collapsedTVI.TreeViewItemTemplateSettings());
            templateSettings->ExpandedGlyphVisibility(winrt::Visibility::Collapsed);
            templateSettings->CollapsedGlyphVisibility(winrt::Visibility::Visible);
        }
        m_collapsedEventSource(*this, *treeViewCollapsedEventArgs);
    }
}

void TreeView::OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    winrt::IDependencyProperty property = args.Property();

    if (property == s_SelectionModeProperty && m_listControl)
    {
        const winrt::TreeViewSelectionMode value = SelectionMode();
        switch (value)
        {
            case winrt::TreeViewSelectionMode::None:
            {
                m_listControl.get().SelectionMode(winrt::ListViewSelectionMode::None);
                UpdateItemsSelectionMode(false);
            }
            break;

            case winrt::TreeViewSelectionMode::Single:
            {
                m_listControl.get().SelectionMode(winrt::ListViewSelectionMode::Single);
                UpdateItemsSelectionMode(false);
            }
            break;

            case winrt::TreeViewSelectionMode::Multiple:
            {
                m_listControl.get().SelectionMode(winrt::ListViewSelectionMode::None);
                UpdateItemsSelectionMode(true);
            }
            break;

        }
    }
    else if (property == s_ItemsSourceProperty)
    {
        winrt::get_self<TreeViewNode>(m_rootNode.get())->IsContentMode(true);

        if (const auto listControl = ListControl())
        {
            const auto viewModel = listControl->ListViewModel();
            viewModel->IsContentMode(true);
        }

        winrt::get_self<TreeViewNode>(m_rootNode.get())->ItemsSource(ItemsSource());
    }
    else if (property == s_SelectedItemProperty)
    {

        const auto items = SelectedItems();
        const auto selected = (items != nullptr && items.Size() > 0) ? items.GetAt(0) : nullptr;
        // Checking if new value is different to the currently internally selected item
        if (args.NewValue() != selected)
        {
            if (const auto listControl = ListControl())
            {
                if (const auto viewModel = listControl->ListViewModel())
                {
                    viewModel->SelectSingleItem(args.NewValue());
                }
            }
        }
    }
}

void TreeView::OnListControlDragItemsStarting(const winrt::IInspectable& sender, const winrt::DragItemsStartingEventArgs& args)
{
    // The app's handler can tear down this TreeView, so keep the originating list alive and don't touch the TreeView
    // after raising the event.
    const auto listControl = sender.try_as<winrt::TreeViewList>();

    const auto treeViewArgs = winrt::make_self<TreeViewDragItemsStartingEventArgs>(args);
    m_dragItemsStartingEventSource(*this, *treeViewArgs);

    // TreeViewList::OnDragItemsStarting already recorded the dragged node. A canceled drag never raises
    // DragItemsCompleted, which clears it, so clear it here; otherwise later drags would count as this TreeView's own.
    if (listControl && args.Cancel())
    {
        winrt::get_self<TreeViewList>(listControl)->DraggedTreeViewNode(nullptr);
    }
}

void TreeView::OnListControlDragItemsCompleted(const winrt::IInspectable& sender, const winrt::DragItemsCompletedEventArgs& args)
{
    const auto newParent = [this, items = args.Items(), listControl = ListControl(), rootNode = m_rootNode.get()]()
    {
        if (listControl && items && items.Size() > 0)
        {
            // Find the dragged item's node with the whole-tree search, as before, not the visible-rows-first lookup that
            // selection uses. When the same item object is in the tree twice, the two can pick different nodes, and the
            // parent reported here should not change.
            const auto item = items.GetAt(0);
            if (const auto draggedNode = listControl->IsContentMode() ? GetAssociatedNode(item) : item.try_as<winrt::TreeViewNode>())
            {
                const auto parentNode = draggedNode.Parent();
                if (parentNode && parentNode != rootNode)
                {
                    return listControl->ItemFromNode(parentNode);
                }
            }
        }
        return static_cast<winrt::IInspectable>(nullptr);
    }();

    const auto treeViewArgs = winrt::make_self<TreeViewDragItemsCompletedEventArgs>(args, newParent);
    m_dragItemsCompletedEventSource(*this, *treeViewArgs);
}

void TreeView::OnListControlSelectionChanged(const winrt::IInspectable& sender, const winrt::SelectionChangedEventArgs& args)
{
    if (SelectionMode() == winrt::TreeViewSelectionMode::Single)
    {
        const bool isNestedSync = m_isSyncingSelection;
        if (isNestedSync)
        {
            m_coalesceSelectionChange = true;
        }
        else
        {
            m_coalesceSelectionChange = false;
        }
        auto resetCoalesceOnUnwind = gsl::finally([this, isNestedSync]()
        {
            if (!isNestedSync)
            {
                m_coalesceSelectionChange = false;
            }
        });

        const auto listControl = ListControl();
        const auto viewModel = listControl ? listControl->ListViewModel() : nullptr;

        winrt::TreeViewNode targetNode{ nullptr };
        winrt::TreeViewNode previousNodeBeforeSync{ nullptr };
        bool hasKnownPreviousNode{ false };

        {
            const bool previousSyncingSelection = m_isSyncingSelection;
            m_isSyncingSelection = true;
            auto resetSyncing = gsl::finally([this, previousSyncingSelection]()
            {
                m_isSyncingSelection = previousSyncingSelection;
            });

            if (listControl && viewModel)
            {
                const int selectedIndex = m_listControl.get().SelectedIndex();
                targetNode = listControl->IsFlatIndexValid(selectedIndex)
                    ? viewModel->GetNodeAt(selectedIndex)
                    : nullptr;
                const auto currentNode = SelectedNode();
                if (currentNode != targetNode)
                {
                    if (!isNestedSync && currentNode)
                    {
                        previousNodeBeforeSync = currentNode;
                        hasKnownPreviousNode = true;
                    }

                    const auto selectedNodes = SelectedNodes();
                    if (selectedNodes.Size() == 1)
                    {
                        selectedNodes.RemoveAt(0);
                    }
                    else if (selectedNodes.Size() > 1)
                    {
                        selectedNodes.Clear();
                    }
                    const int currentSelectedIndex = m_listControl.get().SelectedIndex();
                    const auto refreshedTargetNode = listControl->IsFlatIndexValid(currentSelectedIndex)
                        ? viewModel->GetNodeAt(currentSelectedIndex)
                        : nullptr;
                    if (SelectionMode() == winrt::TreeViewSelectionMode::Single &&
                        targetNode &&
                        refreshedTargetNode == targetNode &&
                        selectedNodes.Size() == 0)
                    {
                        selectedNodes.Append(targetNode);
                    }
                }

                if (!isNestedSync)
                {
                    // Synchronize SelectedItem with SelectedNode, repeating if a callback redirects selection.
                    // Bound the loop to guard against cyclic callbacks.
                    for (int syncPass = 0; syncPass < 8 && SelectionMode() == winrt::TreeViewSelectionMode::Single; ++syncPass)
                    {
                        const auto currentSelectedNode = SelectedNode();
                        const auto newSelectedItem = currentSelectedNode ? viewModel->ItemFromNode(currentSelectedNode) : nullptr;
                        if (SelectedItem() == newSelectedItem)
                        {
                            break;
                        }

                        SelectedItem(newSelectedItem);
                    }

                    // If a cyclic SelectedItemProperty callback prevented convergence within the pass limit,
                    // align SelectedNode with SelectedItem (or clear SelectedItem if unresolvable) so
                    // SelectionChanged does not observe a mismatched pair.
                    if (SelectionMode() == winrt::TreeViewSelectionMode::Single)
                    {
                        const auto currentSelectedNode = SelectedNode();
                        const auto expectedSelectedItem = currentSelectedNode ? viewModel->ItemFromNode(currentSelectedNode) : nullptr;
                        const auto currentSelectedItem = SelectedItem();
                        if (currentSelectedItem != expectedSelectedItem)
                        {
                            const auto syncedNode = currentSelectedItem ? viewModel->NodeFromItem(currentSelectedItem) : nullptr;
                            if (SelectedNode() != syncedNode)
                            {
                                SelectedNode(syncedNode);
                            }
                            if (currentSelectedItem && !syncedNode && SelectedItem() != nullptr)
                            {
                                SelectedItem(nullptr);
                            }
                        }
                    }
                }
            }
        }

        if (isNestedSync || SelectionMode() != winrt::TreeViewSelectionMode::Single)
        {
            return;
        }

        const auto finalNode = SelectedNode();
        const bool shouldCoalesce = m_coalesceSelectionChange || (listControl && viewModel && finalNode != targetNode);
        m_coalesceSelectionChange = false;

        if (!shouldCoalesce)
        {
            RaiseSelectionChanged(args.AddedItems(), args.RemovedItems());
            return;
        }

        const auto initialRemovedItems = args.RemovedItems();
        const bool hadRemovedListItem = initialRemovedItems && initialRemovedItems.Size() > 0;
        const bool hadInitialSelection = hadRemovedListItem || hasKnownPreviousNode;
        const auto initialItem = hadRemovedListItem
            ? initialRemovedItems.GetAt(0)
            : ((hasKnownPreviousNode && viewModel)
                ? viewModel->ItemFromNode(previousNodeBeforeSync)
                : static_cast<winrt::IInspectable>(previousNodeBeforeSync));

        const bool hasFinalSelection = finalNode != nullptr;
        const auto finalItem = (hasFinalSelection && viewModel)
            ? viewModel->ItemFromNode(finalNode)
            : static_cast<winrt::IInspectable>(finalNode);

        if (!hadInitialSelection && !hasFinalSelection)
        {
            return;
        }

        if (hadInitialSelection && hasFinalSelection)
        {
            const bool sameSelection = hasKnownPreviousNode
                ? (finalNode == previousNodeBeforeSync)
                : (finalItem == initialItem);
            if (sameSelection)
            {
                return;
            }
        }

        auto addedItems = winrt::make<Vector<winrt::IInspectable>>();
        if (hasFinalSelection)
        {
            addedItems.Append(finalItem);
        }

        auto removedItems = winrt::make<Vector<winrt::IInspectable>>();
        if (hadInitialSelection)
        {
            removedItems.Append(initialItem);
        }

        RaiseSelectionChanged(addedItems, removedItems);
    }
}

void TreeView::UpdateItemsSelectionMode(bool isMultiSelect)
{
    const auto listControl = ListControl();
    const bool wasMultiSelect = listControl->IsMultiselect();
    if (wasMultiSelect != isMultiSelect)
    {
        winrt::get_self<TreeViewList>(m_listControl.get())->EnableMultiselect(isMultiSelect);
    }

    const auto viewModel = listControl->ListViewModel();
    const int size = viewModel->Size();

    for (int i = 0; i < size; i++)
    {
        const auto updateContainer = listControl->ContainerFromIndex(i).as<winrt::TreeViewItem>();
        if (updateContainer)
        {
            if (isMultiSelect)
            {
                if (const auto targetNode = viewModel->GetNodeAt(i))
                {
                    if (viewModel->IsNodeSelected(targetNode))
                    {
                        winrt::VisualStateManager::GoToState(updateContainer, L"TreeViewMultiSelectEnabledSelected", false);
                    }
                    else
                    {
                        winrt::VisualStateManager::GoToState(updateContainer, L"TreeViewMultiSelectEnabledUnselected", false);
                    }
                }
            }
            else
            {
                if (wasMultiSelect && updateContainer.IsSelected())
                {
                    winrt::get_self<TreeViewItem>(updateContainer)->SyncIsSelectedFromNode(false);
                }
                winrt::VisualStateManager::GoToState(updateContainer, L"TreeViewMultiSelectDisabled", false);
            }
        }
    }
}

void TreeView::RaiseSelectionChanged(const winrt::IVector<winrt::IInspectable> addedItems, const winrt::IVector<winrt::IInspectable> removedItems)
{
    const auto treeViewArgs = winrt::make_self<TreeViewSelectionChangedEventArgs>(addedItems, removedItems);
    m_selectionChangedEventSource(*this, *treeViewArgs);
}

void TreeView::OnApplyTemplate()
{
    winrt::IControlProtected controlProtected = *this;
    m_listControl.set(GetTemplateChildT<winrt::TreeViewList>(c_listControlName, controlProtected));

    if (const auto listControl = m_listControl.get())
    {
        const auto listPtr = winrt::get_self<TreeViewList>(m_listControl.get());
        const auto viewModel = listPtr->ListViewModel();
        if (!m_rootNode.get())
        {
            m_rootNode.set(winrt::TreeViewNode());
        }

        if (ItemsSource())
        {
            viewModel->IsContentMode(true);
        }
        viewModel->PrepareView(m_rootNode.get());
        viewModel->SetOwners(listControl, *this);
        // TreeView is unsealed, so don't use get_weak() here (cppwinrt #1431).
        const auto weakThis = winrt::make_weak(static_cast<winrt::TreeView>(*this));
        viewModel->NodeExpanding([weakThis](const winrt::TreeViewNode& sender, const winrt::IInspectable& args)
        {
            if (const auto strongThis = weakThis.get())
            {
                winrt::get_self<TreeView>(strongThis)->OnNodeExpanding(sender, args);
            }
        });
        viewModel->NodeCollapsed([weakThis](const winrt::TreeViewNode& sender, const winrt::IInspectable& args)
        {
            if (const auto strongThis = weakThis.get())
            {
                winrt::get_self<TreeView>(strongThis)->OnNodeCollapsed(sender, args);
            }
        });

        const auto selectionMode = SelectionMode();
        if (selectionMode == winrt::TreeViewSelectionMode::Single)
        {
            listControl.SelectionMode(winrt::ListViewSelectionMode::Single);
        }
        else
        {
            listControl.SelectionMode(winrt::ListViewSelectionMode::None);
            if (selectionMode == winrt::TreeViewSelectionMode::Multiple)
            {
                UpdateItemsSelectionMode(true);
            }
        }

        m_itemClickRevoker = listControl.ItemClick(winrt::auto_revoke, { this, &TreeView::OnItemClick });
        m_containerContentChangingRevoker = listControl.ContainerContentChanging(winrt::auto_revoke, { this, &TreeView::OnContainerContentChanging });
        m_dragItemsStartingRevoker = listControl.DragItemsStarting(winrt::auto_revoke, { this, &TreeView::OnListControlDragItemsStarting });
        m_dragItemsCompletedRevoker = listControl.DragItemsCompleted(winrt::auto_revoke, { this, &TreeView::OnListControlDragItemsCompleted });
        m_selectionChangedRevoker = listControl.SelectionChanged(winrt::auto_revoke, { this, &TreeView::OnListControlSelectionChanged });

        if (!m_pendingSelectionOps.empty())
        {
            auto pendingOps = std::move(m_pendingSelectionOps);
            ClearPendingSelectionState();

            const uint64_t replayGeneration = m_pendingReplayGeneration;
            size_t i = 0;
            while (i < pendingOps.size() && m_pendingReplayGeneration == replayGeneration)
            {
                const auto kind = pendingOps[i].kind;
                switch (kind)
                {
                case PendingSelectionOpKind::SelectAll:
                    if (SelectionMode() == winrt::TreeViewSelectionMode::Multiple)
                    {
                        viewModel->SelectAll();
                    }
                    ++i;
                    break;
                case PendingSelectionOpKind::DeselectAll:
                    viewModel->DeselectAll();
                    ++i;
                    break;
                case PendingSelectionOpKind::SelectItem:
                {
                    auto batch = winrt::make<Vector<winrt::IInspectable>>();
                    while (i < pendingOps.size() && pendingOps[i].kind == PendingSelectionOpKind::SelectItem)
                    {
                        if (pendingOps[i].item)
                        {
                            batch.Append(pendingOps[i].item);
                        }
                        ++i;
                    }
                    if (batch.Size() > 0)
                    {
                        viewModel->SelectItems(batch);
                    }
                    break;
                }
                case PendingSelectionOpKind::DeselectItem:
                {
                    auto batch = winrt::make<Vector<winrt::IInspectable>>();
                    while (i < pendingOps.size() && pendingOps[i].kind == PendingSelectionOpKind::DeselectItem)
                    {
                        if (pendingOps[i].item)
                        {
                            batch.Append(pendingOps[i].item);
                        }
                        ++i;
                    }
                    if (batch.Size() > 0)
                    {
                        viewModel->DeselectItems(batch);
                    }
                    break;
                }
                }
            }
        }
    }
}

winrt::TreeViewNode TreeView::GetAssociatedNode(winrt::IInspectable item)
{
    return GetAssociatedNodeImpl(item, m_rootNode.get());
}

winrt::TreeViewNode TreeView::GetAssociatedNodeImpl(winrt::IInspectable const& item, winrt::TreeViewNode const& node)
{
    if (auto&& content = node.Content())
    {
        if (content == item)
        {
            return node;
        }
    }

    for (auto&& childNode : node.Children())
    {
        if (auto result = GetAssociatedNodeImpl(item, childNode))
        {
            return result;
        }
    }
    return nullptr;
}