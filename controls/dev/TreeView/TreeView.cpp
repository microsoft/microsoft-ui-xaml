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
    m_pendingSelectedNodes.set(winrt::make<Vector<winrt::TreeViewNode>>());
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
    const auto selectedNodes = SelectedNodes();
    if (selectedNodes.Size() > 0)
    {
        selectedNodes.Clear();
    }
    if (node)
    {
        selectedNodes.Append(node);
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

    return nullptr;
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

void TreeView::SelectAll()
{
    const auto vm = ListControl()->ListViewModel();
    vm->SelectAll();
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

        UpdateSelectedValue();
    }
    else if (property == s_SelectedValuePathProperty)
    {
        UpdateSelectedValue();
    }
    else if (property == s_SelectedValueProperty)
    {
        if (!m_isUpdatingSelectedValue)
        {
            SelectItemByValue(args.NewValue());
        }
    }
}

void TreeView::OnListControlDragItemsStarting(const winrt::IInspectable& sender, const winrt::DragItemsStartingEventArgs& args)
{
    const auto treeViewArgs = winrt::make_self<TreeViewDragItemsStartingEventArgs>(args);
    m_dragItemsStartingEventSource(*this, *treeViewArgs);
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
    if (listControl->IsMultiselect() != isMultiSelect)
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

        if (m_pendingSelectedNodes && m_pendingSelectedNodes.get().Size() > 0)
        {
            const auto selectedNodes = viewModel->GetSelectedNodes();
            for (auto&& node : m_pendingSelectedNodes.get())
            {
                selectedNodes.Append(node);
            }
            m_pendingSelectedNodes.get().Clear();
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

void TreeView::UpdateSelectedValue()
{
    if (m_isUpdatingSelectedValue)
    {
        return;
    }

    m_isUpdatingSelectedValue = true;
    auto resetGuard = gsl::finally([this]()
    {
        m_isUpdatingSelectedValue = false;
    });

    const auto newValue = EvaluateSelectedValuePath(SelectedItem(), SelectedValuePath());
    if (!AreValuesEqual(SelectedValue(), newValue))
    {
        SelectedValue(newValue);
    }
}

void TreeView::SelectItemByValue(winrt::IInspectable const& targetValue)
{
    if (!targetValue)
    {
        if (SelectedItem() != nullptr)
        {
            SelectedItem(nullptr);
        }
        return;
    }

    const auto matchingItem = FindItemByValue(m_rootNode.get(), targetValue, SelectedValuePath());
    if (matchingItem && SelectedItem() != matchingItem)
    {
        SelectedItem(matchingItem);
    }
}

winrt::IInspectable TreeView::EvaluateSelectedValuePath(winrt::IInspectable const& item, winrt::hstring const& path) const
{
    if (!item)
    {
        return nullptr;
    }

    if (path.empty())
    {
        return item;
    }

    winrt::Border bindingTarget;
    winrt::Binding binding;
    binding.Source(item);
    binding.Path(winrt::PropertyPath(path));
    binding.Mode(winrt::BindingMode::OneTime);

    winrt::BindingOperations::SetBinding(bindingTarget, winrt::FrameworkElement::TagProperty(), binding);
    auto value = bindingTarget.Tag();
    bindingTarget.ClearValue(winrt::FrameworkElement::TagProperty());
    return value;
}

winrt::IInspectable TreeView::FindItemByValue(
    winrt::TreeViewNode const& node,
    winrt::IInspectable const& targetValue,
    winrt::hstring const& path) const
{
    if (!node)
    {
        return nullptr;
    }

    const auto listControl = ListControl();
    const bool isContentMode = listControl && listControl->IsContentMode();
    if (node != m_rootNode.get())
    {
        const auto item = isContentMode ? node.Content() : static_cast<winrt::IInspectable>(node);
        if (item)
        {
            const auto candidateValue = EvaluateSelectedValuePath(item, path);
            if (AreValuesEqual(candidateValue, targetValue))
            {
                return item;
            }
        }
    }

    for (auto const& childNode : node.Children())
    {
        if (auto match = FindItemByValue(childNode, targetValue, path))
        {
            return match;
        }
    }

    return nullptr;
}

/* static */
bool TreeView::AreValuesEqual(winrt::IInspectable const& lhs, winrt::IInspectable const& rhs)
{
    if (lhs == rhs)
    {
        return true;
    }

    if (!lhs || !rhs)
    {
        return false;
    }

    const auto lhsProp = lhs.try_as<winrt::IPropertyValue>();
    const auto rhsProp = rhs.try_as<winrt::IPropertyValue>();
    if (!lhsProp || !rhsProp || lhsProp.Type() != rhsProp.Type())
    {
        return false;
    }

    switch (lhsProp.Type())
    {
    case winrt::PropertyType::String:
        return lhsProp.GetString() == rhsProp.GetString();
    case winrt::PropertyType::Int32:
        return lhsProp.GetInt32() == rhsProp.GetInt32();
    case winrt::PropertyType::UInt32:
        return lhsProp.GetUInt32() == rhsProp.GetUInt32();
    case winrt::PropertyType::Int64:
        return lhsProp.GetInt64() == rhsProp.GetInt64();
    case winrt::PropertyType::UInt64:
        return lhsProp.GetUInt64() == rhsProp.GetUInt64();
    case winrt::PropertyType::Int16:
        return lhsProp.GetInt16() == rhsProp.GetInt16();
    case winrt::PropertyType::UInt16:
        return lhsProp.GetUInt16() == rhsProp.GetUInt16();
    case winrt::PropertyType::UInt8:
        return lhsProp.GetUInt8() == rhsProp.GetUInt8();
    case winrt::PropertyType::Single:
        return lhsProp.GetSingle() == rhsProp.GetSingle();
    case winrt::PropertyType::Double:
        return lhsProp.GetDouble() == rhsProp.GetDouble();
    case winrt::PropertyType::Boolean:
        return lhsProp.GetBoolean() == rhsProp.GetBoolean();
    case winrt::PropertyType::Guid:
        return lhsProp.GetGuid() == rhsProp.GetGuid();
    case winrt::PropertyType::Char16:
        return lhsProp.GetChar16() == rhsProp.GetChar16();
    default:
        return false;
    }
}