// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <common.h>
#include "ItemsRepeater.common.h"
#include "SelectionNode.h"
#include "SelectionModel.h"
#include "IndexPath.h"

SelectionNode::SelectionNode(SelectionModel* manager, SelectionNode* parent) :
    m_manager(manager), m_parent(parent), m_source(manager), m_dataSource(manager)
{
    m_source.set(nullptr);
    m_dataSource.set(nullptr);
}

SelectionNode::~SelectionNode()
{
    UnhookCollectionChangedHandler();
}

winrt::IInspectable SelectionNode::Source()
{
    return m_source.get();
}

void SelectionNode::Source(const winrt::IInspectable& value)
{
    if (m_source.get() != value)
    {
        ClearSelection();
        UnhookCollectionChangedHandler();

        m_source.set(value);

        // Setup ItemsSourceView
        auto newDataSource = value.try_as<winrt::ItemsSourceView>();
        if (value && !newDataSource)
        {
            newDataSource = winrt::ItemsSourceView(value);
        }

        m_dataSource.set(newDataSource);

        HookupCollectionChangedHandler();
        OnSelectionChanged();
    }
}

winrt::ItemsSourceView SelectionNode::ItemsSourceView()
{
    return m_dataSource.get();
}

int SelectionNode::DataCount()
{
    return m_dataSource == nullptr ? 0 : m_dataSource.get().Count();
}

int SelectionNode::ChildrenNodeCount()
{
    return static_cast<int>(m_childrenNodes.size());
}

int SelectionNode::RealizedChildrenNodeCount()
{
    return m_realizedChildrenNodeCount;
}

int SelectionNode::AnchorIndex()
{
    return m_anchorIndex;
}

void SelectionNode::AnchorIndex(int value)
{
    m_anchorIndex = value;
}

winrt::IndexPath SelectionNode::IndexPath()
{
    std::vector<int> path;
    auto parent = m_parent;
    auto child = this;
    while (parent != nullptr)
    {
        auto childNodes = parent->m_childrenNodes;
        auto it = std::find_if(childNodes.cbegin(), childNodes.cend(), [&child](const auto& item) {return item.get() == child;});
        const auto index = static_cast<int>(distance(childNodes.cbegin(), it));
        assert(index >= 0);
        // we are walking up to the parent, so the path will be backwards
        path.insert(path.begin(), index);
        child = parent;
        parent = parent->m_parent;
    }

    return winrt::make<::IndexPath>(path);
}

// For a genuine tree view, we dont know which node is leaf until we 
// actually walk to it, so currently the tree builds up to the leaf. I don't 
// create a bunch of leaf node instances - instead i use the same instance m_leafNode to avoid 
// an explosion of node objects. However, I'm still creating the m_childrenNodes 
// collection unfortunately.
std::shared_ptr<SelectionNode> SelectionNode::GetAt(int index, bool realizeChild)
{
    std::shared_ptr<SelectionNode> child = nullptr;
    if (realizeChild)
    {
        if (m_childrenNodes.size() == 0)
        {
            if (m_dataSource != nullptr)
            {
                for (int i = 0; i < m_dataSource.get().Count(); i++)
                {
                    m_childrenNodes.emplace_back(nullptr);
                }
            }
        }

        MUX_ASSERT(0 <= index && index <= static_cast<int>(m_childrenNodes.size()));

        if (m_childrenNodes.at(index) == nullptr)
        {
            auto childData = m_dataSource.get().GetAt(index);
            if (childData != nullptr)
            {
                auto const childDataIndexPath = winrt::get_self<class IndexPath>(IndexPath())->CloneWithChildIndex(index);
                auto resolvedChild = m_manager->ResolvePath(childData, childDataIndexPath);
                if (resolvedChild != nullptr)
                {
                    child = std::make_shared<SelectionNode>(m_manager, this /* parent */);
                    child->Source(resolvedChild);
                }
                else
                {
                    child = m_manager->SharedLeafNode();
                }
            }
            else
            {
                child = m_manager->SharedLeafNode();
            }

            m_childrenNodes[index] = child;
            m_realizedChildrenNodeCount++;
        }
        else
        {
            child = m_childrenNodes[index];
        }
    }
    else
    {
        if (m_childrenNodes.size() > 0)
        {
            MUX_ASSERT(0 <= index && index <= static_cast<int>(m_childrenNodes.size()));
            child = m_childrenNodes[index];
        }
    }

    return child;
}

int SelectionNode::SelectedCount()
{
    return m_selectedCount;
}

bool SelectionNode::IsSelected(int index)
{
    const auto range = std::upper_bound(
        m_selected.begin(),
        m_selected.end(),
        index,
        [](int value, const IndexRange& candidate)
        {
            return value < candidate.Begin();
        });

    if (range == m_selected.begin())
    {
        return false;
    }

    return std::prev(range)->Contains(index);
}

// True  -> Selected
// False -> Not Selected
// Null  -> Some descendents are selected and some are not
winrt::IReference<bool> SelectionNode::IsSelectedWithPartial()
{
    auto isSelected = winrt::PropertyValue::CreateBoolean(false).as<winrt::IReference<bool>>();
    if (m_parent)
    {
        auto parentsChildren = m_parent->m_childrenNodes;
        const auto it = std::find_if(parentsChildren.cbegin(), parentsChildren.cend(), [this](const std::shared_ptr<SelectionNode>& node) { return node.get() == this; });
        if (it != parentsChildren.end())
        {
            const auto myIndexInParent = static_cast<int>(it - parentsChildren.begin());
            isSelected = m_parent->IsSelectedWithPartial(myIndexInParent);
        }
    }

    return isSelected;
}

// True  -> Selected
// False -> Not Selected
// Null  -> Some descendents are selected and some are not
winrt::IReference<bool> SelectionNode::IsSelectedWithPartial(int index)
{
    SelectionState selectionState = SelectionState::NotSelected;
    MUX_ASSERT(index >= 0);

    if (m_childrenNodes.size() == 0 || // no nodes realized
        static_cast<int>(m_childrenNodes.size()) <= index || // target node is not realized 
        !m_childrenNodes[index] || // target node is not realized
        m_childrenNodes[index] == m_manager->SharedLeafNode())  // target node is a leaf node.
    {
        // Ask parent if the target node is selected.
        selectionState = IsSelected(index) ? SelectionState::Selected : SelectionState::NotSelected;
    }
    else
    {
        // targetNode is the node representing the index. This node is the parent. 
        // targetNode is a non-leaf node, containing one or many children nodes. Evaluate 
        // based on children of targetNode.
        auto targetNode = m_childrenNodes[index];
        selectionState = targetNode->EvaluateIsSelectedBasedOnChildrenNodes();
    }

    return ConvertToNullableBool(selectionState);
}

int SelectionNode::SelectedIndex()
{
    return SelectedCount() > 0 ? SelectedIndices().at(0) : -1;
}

void SelectionNode::SelectedIndex(int value)
{
    if (IsValidIndex(value) && (SelectedCount() != 1 || !IsSelected(value)))
    {
        ClearSelection();

        if (value != -1)
        {
            Select(value, true);
        }
    }
}

const std::vector<int>& SelectionNode::SelectedIndices()
{
    if (!m_selectedIndicesCacheIsValid)
    {
        m_selectedIndicesCacheIsValid = true;
        m_selectedIndicesCached.reserve(m_selectedCount);
        for (const auto& range : m_selected)
        {
            const int64_t rangeEnd = range.End();
            for (int64_t index = range.Begin(); index <= rangeEnd; index++)
            {
                m_selectedIndicesCached.emplace_back(static_cast<int>(index));
            }
        }
    }

    return m_selectedIndicesCached;
}

bool SelectionNode::Select(int index, bool select)
{
    return Select(index, select, true /* raiseOnSelectionChanged */);
}

bool SelectionNode::ToggleSelect(int index)
{
    return Select(index, !IsSelected(index));
}

void SelectionNode::SelectAll()
{
    if (m_dataSource)
    {
        const auto size = m_dataSource.get().Count();
        if (size > 0)
        {
            SelectRange(IndexRange(0, size - 1), true /* select */);
        }
    }
}

void SelectionNode::Clear()
{
    ClearSelection();
}

bool SelectionNode::SelectRange(const IndexRange& range, bool select)
{
    if (IsValidIndex(range.Begin()) && IsValidIndex(range.End()))
    {
        if (select)
        {
            AddRange(range, true /* raiseOnSelectionChanged */);
        }
        else
        {
            RemoveRange(range, true /* raiseOnSelectionChanged */);
        }

        return true;
    }

    return false;
}

void SelectionNode::HookupCollectionChangedHandler()
{
    if (m_dataSource)
    {
        // Use weak references to both SelectionModel and this node so a still-rooted
        // ItemsSourceView does not notify a GC-unreachable SelectionModel before teardown.
        m_itemsSourceViewChanged = m_dataSource.get().CollectionChanged(
            winrt::auto_revoke,
            [weakManager = winrt::make_weak(static_cast<winrt::SelectionModel>(*m_manager)), weakNode = weak_from_this()](
                const winrt::IInspectable& sender,
                const winrt::NotifyCollectionChangedEventArgs& args)
            {
                if (auto const strongManager = weakManager.get())
                {
                    if (auto const strongNode = weakNode.lock())
                    {
                        strongNode->OnSourceListChanged(sender, args);
                    }
                }
            });
    }
}

void SelectionNode::UnhookCollectionChangedHandler()
{
        m_itemsSourceViewChanged.revoke();
}

bool SelectionNode::IsValidIndex(int index)
{
    return (ItemsSourceView() == nullptr || (index >= 0 && index < ItemsSourceView().Count()));
}

int64_t SelectionNode::RangeLength(const IndexRange& range)
{
    return static_cast<int64_t>(range.End()) - range.Begin() + 1;
}

void SelectionNode::AppendRangeAndMerge(std::vector<IndexRange>& ranges, int64_t begin, int64_t end)
{
    MUX_ASSERT(begin <= end);

    if (!ranges.empty() &&
        begin <= static_cast<int64_t>(ranges.back().End()) + 1)
    {
        begin = std::min(begin, static_cast<int64_t>(ranges.back().Begin()));
        end = std::max(end, static_cast<int64_t>(ranges.back().End()));
        ranges.back() = IndexRange(static_cast<int>(begin), static_cast<int>(end));
    }
    else
    {
        ranges.emplace_back(static_cast<int>(begin), static_cast<int>(end));
    }
}

void SelectionNode::AddRange(const IndexRange& addRange, bool raiseOnSelectionChanged)
{
    int64_t mergedBegin = addRange.Begin();
    int64_t mergedEnd = addRange.End();
    auto first = std::lower_bound(
        m_selected.begin(),
        m_selected.end(),
        addRange.Begin(),
        [](const IndexRange& range, int begin)
        {
            return static_cast<int64_t>(range.End()) + 1 < begin;
        });
    auto last = first;
    int64_t alreadySelected = 0;

    while (last != m_selected.end() &&
           static_cast<int64_t>(last->Begin()) <= mergedEnd + 1)
    {
        mergedBegin = std::min(mergedBegin, static_cast<int64_t>(last->Begin()));
        mergedEnd = std::max(mergedEnd, static_cast<int64_t>(last->End()));
        alreadySelected += RangeLength(*last);
        ++last;
    }

    const int64_t newlySelected = mergedEnd - mergedBegin + 1 - alreadySelected;
    if (newlySelected == 0)
    {
        return;
    }

    const IndexRange merged(static_cast<int>(mergedBegin), static_cast<int>(mergedEnd));
    if (first == last)
    {
        m_selected.insert(first, merged);
    }
    else
    {
        *first = merged;
        m_selected.erase(std::next(first), last);
    }

    m_selectedCount += static_cast<int>(newlySelected);

    if (raiseOnSelectionChanged)
    {
        OnSelectionChanged();
    }
}

void SelectionNode::RemoveRange(const IndexRange& removeRange, bool raiseOnSelectionChanged)
{
    const int removeBegin = removeRange.Begin();
    const int removeEnd = removeRange.End();
    const auto first = std::lower_bound(
        m_selected.begin(),
        m_selected.end(),
        removeBegin,
        [](const IndexRange& range, int begin)
        {
            return range.End() < begin;
        });
    auto last = first;
    int64_t removedCount = 0;

    while (last != m_selected.end() && last->Begin() <= removeEnd)
    {
        removedCount += static_cast<int64_t>(std::min(last->End(), removeEnd)) - std::max(last->Begin(), removeBegin) + 1;
        ++last;
    }

    if (removedCount == 0)
    {
        return;
    }

    // Only the first and last affected ranges can keep a piece outside the removed range.
    IndexRange pieces[2];
    int pieceCount = 0;
    if (first->Begin() < removeBegin)
    {
        pieces[pieceCount++] = IndexRange(first->Begin(), removeBegin - 1);
    }

    const int lastEnd = std::prev(last)->End();
    if (lastEnd > removeEnd)
    {
        pieces[pieceCount++] = IndexRange(removeEnd + 1, lastEnd);
    }

    if (pieceCount <= std::distance(first, last))
    {
        const auto piecesEnd = std::copy(pieces, pieces + pieceCount, first);
        m_selected.erase(piecesEnd, last);
    }
    else
    {
        // A single range was split in two.
        *first = pieces[1];
        m_selected.insert(first, pieces[0]);
    }

    m_selectedCount -= static_cast<int>(removedCount);

    if (raiseOnSelectionChanged)
    {
        OnSelectionChanged();
    }
}

void SelectionNode::ClearSelection()
{
    // Deselect all items
    if (m_selected.size() > 0)
    {
        m_selected.clear();
        OnSelectionChanged();
    }

    m_selectedCount = 0;
    AnchorIndex(-1);

    // This will throw away all the children SelectionNodes
    // causing them to be unhooked from their data source. This
    // essentially cleans up the tree.
    m_childrenNodes.clear();
}

bool SelectionNode::Select(int index, bool select, bool raiseOnSelectionChanged)
{
    if (IsValidIndex(index))
    {
        // Ignore duplicate selection calls
        if (IsSelected(index) == select)
        {
            return true;
        }

        const auto range = IndexRange(index, index);

        if (select)
        {
            AddRange(range, raiseOnSelectionChanged);
        }
        else
        {
            RemoveRange(range, raiseOnSelectionChanged);
        }

        return true;
    }

    return false;
}

void SelectionNode::OnSourceListChanged(const winrt::IInspectable& dataSource, const winrt::NotifyCollectionChangedEventArgs& args)
{
    bool selectionInvalidated = false;
    switch (args.Action())
    {
        case winrt::NotifyCollectionChangedAction::Add:
        {
            selectionInvalidated = OnItemsAdded(args.NewStartingIndex(), args.NewItems().Size());
            break;
        }

        case winrt::NotifyCollectionChangedAction::Remove:
        {
            selectionInvalidated = OnItemsRemoved(args.OldStartingIndex(), args.OldItems().Size());
            break;
        }

        case winrt::NotifyCollectionChangedAction::Reset:
        {
            ClearSelection();
            selectionInvalidated = true;
            break;
        }

        case winrt::NotifyCollectionChangedAction::Replace:
        {
            selectionInvalidated = OnItemsRemoved(args.OldStartingIndex(), args.OldItems().Size());
            selectionInvalidated |= OnItemsAdded(args.NewStartingIndex(), args.NewItems().Size());
            break;
        }

        case winrt::NotifyCollectionChangedAction::Move:
            break;
    }

    if (selectionInvalidated)
    {
        OnSelectionChanged();
        m_manager->OnSelectionInvalidatedDueToCollectionChange();
    }
}

bool SelectionNode::OnItemsAdded(int index, int count)
{
    bool selectionInvalidated = false;
    std::vector<IndexRange> updated;
    updated.reserve(m_selected.size() + 1);

    for (const auto& range : m_selected)
    {
        if (range.End() < index)
        {
            AppendRangeAndMerge(updated, range.Begin(), range.End());
        }
        else
        {
            if (range.Begin() >= index)
            {
                AppendRangeAndMerge(
                    updated,
                    static_cast<int64_t>(range.Begin()) + count,
                    static_cast<int64_t>(range.End()) + count);
            }
            else
            {
                AppendRangeAndMerge(updated, range.Begin(), index - 1);
                AppendRangeAndMerge(
                    updated,
                    static_cast<int64_t>(index) + count,
                    static_cast<int64_t>(range.End()) + count);
            }

            selectionInvalidated = true;
        }
    }

    if (selectionInvalidated)
    {
        m_selected.swap(updated);
    }

    // Update for non-leaf if we are tracking non-leaf nodes
    if (m_childrenNodes.size() > 0)
    {
        selectionInvalidated = true;
        for (int i = 0; i < count; i++)
        {
            m_childrenNodes.insert(m_childrenNodes.begin() + index, nullptr);
        }
    }

    //Adjust the anchor
    if (AnchorIndex() >= index)
    {
        AnchorIndex(AnchorIndex() + count);
    }

    // Check if adding a node invalidated an ancestors
    // selection state. For example if parent was selected before
    // adding a new item makes the parent partially selected now.
    if (!selectionInvalidated)
    {
        auto parent = m_parent;
        while (parent)
        {
            auto isSelected = parent->IsSelectedWithPartial();
            // If a parent is selected, then it will become partially selected.
            // If it is not selected or partially selected - there is no change.
            if (isSelected && isSelected.Value())
            {
                selectionInvalidated = true;
                break;
            }

            parent = parent->m_parent;
        }
    }

    return selectionInvalidated;
}

bool SelectionNode::OnItemsRemoved(int index, int count)
{
    bool selectionInvalidated = false;

    if (ItemsSourceView().Count() > 0)
    {
        const int64_t removeBegin = index;
        const int64_t removeEnd = static_cast<int64_t>(index) + count - 1;
        int64_t removedCount = 0;
        std::vector<IndexRange> updated;
        updated.reserve(m_selected.size() + 1);

        for (const auto& range : m_selected)
        {
            const int64_t rangeBegin = range.Begin();
            const int64_t rangeEnd = range.End();

            if (rangeEnd < removeBegin)
            {
                AppendRangeAndMerge(updated, rangeBegin, rangeEnd);
                continue;
            }

            const int64_t overlapBegin = std::max(rangeBegin, removeBegin);
            const int64_t overlapEnd = std::min(rangeEnd, removeEnd);
            if (overlapBegin <= overlapEnd)
            {
                removedCount += overlapEnd - overlapBegin + 1;
            }

            if (rangeBegin < removeBegin)
            {
                AppendRangeAndMerge(updated, rangeBegin, removeBegin - 1);
            }

            if (rangeEnd > removeEnd)
            {
                AppendRangeAndMerge(
                    updated,
                    std::max(rangeBegin, removeEnd + 1) - count,
                    rangeEnd - count);
            }

            selectionInvalidated = true;
        }

        if (selectionInvalidated)
        {
            m_selected.swap(updated);
            m_selectedCount -= static_cast<int>(removedCount);
        }

        // Update for non-leaf if we are tracking non-leaf nodes
        if (m_childrenNodes.size() > 0)
        {
            selectionInvalidated = true;
            for (int i = 0; i < count; i++)
            {
                if (m_childrenNodes[index])
                {
                    m_realizedChildrenNodeCount--;
                }
                m_childrenNodes.erase(m_childrenNodes.begin() + index);
            }
        }

        //Adjust the anchor
        if (AnchorIndex() >= index)
        {
            AnchorIndex(AnchorIndex() - count);
        }
    }
    else
    {
        // No more items in the list, clear
        ClearSelection();
        m_realizedChildrenNodeCount = 0;
        selectionInvalidated = true;
    }

    // Check if removing a node invalidated an ancestors
    // selection state. For example if parent was partially selected before
    // removing an item, it could be selected now.
    if (!selectionInvalidated)
    {
        auto parent = m_parent;
        while (parent)
        {
            auto isSelected = parent->IsSelectedWithPartial();
            // If a parent is partially selected, then it will become selected.
            // If it is selected or not selected - there is no change.
            if (!isSelected)
            {
                selectionInvalidated = true;
                break;
            }

            parent = parent->m_parent;
        }
    }

    return selectionInvalidated;
}

void SelectionNode::OnSelectionChanged()
{
    m_selectedIndicesCacheIsValid = false;
    m_selectedIndicesCached.clear();
}

/* static */
winrt::IReference<bool> SelectionNode::ConvertToNullableBool(SelectionState isSelected)
{
    winrt::IReference<bool> result = nullptr; // PartiallySelected
    if (isSelected == SelectionState::Selected)
    {
        result = winrt::PropertyValue::CreateBoolean(true).as<winrt::IReference<bool>>();
    }
    else if (isSelected == SelectionState::NotSelected)
    {
        result = winrt::PropertyValue::CreateBoolean(false).as<winrt::IReference<bool>>();
    }

    return result;
}

SelectionState SelectionNode::EvaluateIsSelectedBasedOnChildrenNodes()
{
    SelectionState selectionState = SelectionState::NotSelected;
    const int realizedChildrenNodeCount = RealizedChildrenNodeCount();
    int selectedCount = SelectedCount();

    if (realizedChildrenNodeCount != 0 || selectedCount != 0)
    {
        // There are realized children or some selected leaves.
        const int dataCount = DataCount();
        if (realizedChildrenNodeCount == 0 && selectedCount > 0)
        {
            // All nodes are leaves under it - we didn't create children nodes as an optimization.
            // See if all/some or none of the leaves are selected.
            selectionState = dataCount != selectedCount ?
                SelectionState::PartiallySelected :
                dataCount == selectedCount ? SelectionState::Selected : SelectionState::NotSelected;
        }
        else
        {
            // There are child nodes, walk them individually and evaluate based on each child
            // being selected/not selected or partially selected.
            selectedCount = 0;
            int notSelectedCount = 0;
            for (int i = 0; i < ChildrenNodeCount(); i++)
            {
                if (auto child = GetAt(i, false /* realizeChild */))
                {
                    // child is realized, ask it.
                    auto isChildSelected = IsSelectedWithPartial(i);
                    if (isChildSelected == nullptr)
                    {
                        selectionState = SelectionState::PartiallySelected;
                        break;
                    }
                    else if (isChildSelected.Value())
                    {
                        selectedCount++;
                    }
                    else
                    {
                        notSelectedCount++;
                    }
                }
                else
                {
                    // not realized.
                    if (IsSelected(i))
                    {
                        selectedCount++;
                    }
                    else
                    {
                        notSelectedCount++;
                    }
                }

                if (selectedCount > 0 && notSelectedCount > 0)
                {
                    selectionState = SelectionState::PartiallySelected;
                    break;
                }
            }

            if (selectionState != SelectionState::PartiallySelected)
            {
                if (selectedCount != 0 && selectedCount != dataCount)
                {
                    selectionState = SelectionState::PartiallySelected;
                }
                else
                {
                    selectionState = selectedCount == dataCount ? SelectionState::Selected : SelectionState::NotSelected;
                }
            }
        }
    }

    return selectionState;
}
