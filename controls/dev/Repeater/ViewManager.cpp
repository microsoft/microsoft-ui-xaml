// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "ItemsRepeater.common.h"
#include "ViewManager.h"
#include "ItemsRepeater.h"
#include "RepeaterTestHooks.h"

ViewManager::ViewManager(ItemsRepeater* owner) :
    m_owner(owner),
    m_resetPool(owner),
    m_lastFocusedElement(owner),
    m_phaser(owner),
    m_ElementFactoryGetArgs(owner),
    m_ElementFactoryRecycleArgs(owner)
{
    // ItemsRepeater is not fully constructed yet. Don't interact with it.
}

winrt::UIElement ViewManager::GetElement(int index, bool forceCreate, bool suppressAutoRecycle)
{
    bool elementIsAnchor = false;
    winrt::UIElement element = forceCreate ? nullptr : GetElementIfAlreadyHeldByLayout(index);

    if (!element)
    {
        // check if this is the anchor made through repeater in preparation 
        // for a bring into view.
        if (auto madeAnchor = m_owner->MadeAnchor())
        {
            auto anchorVirtInfo = ItemsRepeater::TryGetVirtualizationInfo(madeAnchor);
            if (anchorVirtInfo->Index() == index)
            {
                element = madeAnchor;
                elementIsAnchor = true;

#ifdef DBG
                if (VirtualizationInfo::GetLogItemIndex() == index)
                {
                    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"Returning anchor element.", VirtualizationInfo::GetLogItemIndex());
                }
#endif // DBG
            }
        }
    }

    if (!element) { element = GetElementFromUniqueIdResetPool(index); };

    if (!element || elementIsAnchor)
    {
        // When elementIsAnchor is True and 'element' is already set, it still needs to be removed from
        // the pinned pool if it happens to be in there, for example because it has keyboard focus.
        winrt::UIElement elementFromPool = GetElementFromPinnedElements(index);
        MUX_ASSERT(!elementFromPool || !element || elementFromPool == element);

#ifdef DBG
        if (elementIsAnchor && elementFromPool && VirtualizationInfo::GetLogItemIndex() == index)
        {
            ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"Anchor element removed from pinned pool.", VirtualizationInfo::GetLogItemIndex());
        }
#endif // DBG

        if (!element && elementFromPool)
        {
            element = elementFromPool;
        }
    }

    if (!element) { element = GetElementFromElementFactory(index); }

    auto virtInfo = ItemsRepeater::TryGetVirtualizationInfo(element);
    if (suppressAutoRecycle)
    {
        virtInfo->AutoRecycleCandidate(false);
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_IND_STR_STR_INT, METH_NAME, this, m_owner->Indent(), L"Not AutoRecycleCandidate", L"virtInfo Index:", virtInfo->Index());
    }
    else
    {
        virtInfo->AutoRecycleCandidate(true);
        virtInfo->KeepAlive(true);
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_IND_STR_STR_INT, METH_NAME, this, m_owner->Indent(), L"AutoRecycleCandidate", L"virtInfo Index:", virtInfo->Index());
    }

#ifdef DBG
    if (VirtualizationInfo::GetLogItemIndex() == index)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_PTR_INT, METH_NAME, this, winrt::get_abi(element), VirtualizationInfo::GetLogItemIndex());
    }
#endif // DBG

    MUX_ASSERT(virtInfo->Owner() == ElementOwner::Layout);

    return element;
}

void ViewManager::ClearElement(const winrt::UIElement& element, bool isClearedDueToCollectionChange)
{
    const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
    const int index = virtInfo->Index();
    const bool cleared =
        ClearElementToUniqueIdResetPool(element, virtInfo) ||
        ClearElementToAnimator(element, virtInfo) ||
        ClearElementToPinnedPool(element, virtInfo, isClearedDueToCollectionChange);

    if (!cleared)
    {
        if (!ClearElementToElementFactory(element))
        {
            // An ElementClearing handler cleared this element first, which already updated the realized range.
            return;
        }
    }

    // Both First and Last indices need to be valid or default.
    MUX_ASSERT((m_firstRealizedElementIndexHeldByLayout == FirstRealizedElementIndexDefault && m_lastRealizedElementIndexHeldByLayout == LastRealizedElementIndexDefault) ||
        (m_firstRealizedElementIndexHeldByLayout != FirstRealizedElementIndexDefault && m_lastRealizedElementIndexHeldByLayout != LastRealizedElementIndexDefault));

    if (index == m_firstRealizedElementIndexHeldByLayout && index == m_lastRealizedElementIndexHeldByLayout)
    {
        // First and last were pointing to the same element and that is going away.
        InvalidateRealizedIndicesHeldByLayout();
    }
    else if (index == m_firstRealizedElementIndexHeldByLayout)
    {
        // The FirstElement is going away, shrink the range by one.
        ++m_firstRealizedElementIndexHeldByLayout;
    }
    else if (index == m_lastRealizedElementIndexHeldByLayout)
    {
        // Last element is going away, shrink the range by one at the end.
        --m_lastRealizedElementIndexHeldByLayout;
    }
    else
    {
        // Index is either outside the range we are keeping track of or inside the range.
        // In both these cases, we just keep the range we have. If this clear was due to 
        // a collection change, then in the CollectionChanged event, we will invalidate these guys.
    }
}

void ViewManager::RecycleWithoutOwner(bool recycleWithoutOwner)
{
    m_recycleWithoutOwner = recycleWithoutOwner;
}

// We need to clear the datacontext to prevent crashes from happening,
//  however we only do that if we were the ones setting it.
// That is when one of the following is the case (numbering taken from line ~642):
// 1.2    No ItemTemplate, data is not a UIElement
// 2.1    ItemTemplate, data is not FrameworkElement
// 2.2.2  Itemtemplate, data is FrameworkElement, ElementFactory returned Element different to data
//
// In all of those three cases, we the ItemTemplateShim is NOT null.
// Luckily when we create the items, we store whether we were the once setting the DataContext.
// Returns false when an ElementClearing handler already cleared the element (for example by changing ItemTemplate).
bool ViewManager::ClearElementToElementFactory(const winrt::UIElement& element)
{
    auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
    const auto ownerBeforeClearing = virtInfo->Owner();

    m_owner->OnElementClearing(element);

    if (virtInfo->Owner() != ownerBeforeClearing)
    {
        // A handler cleared this element again (changing ItemTemplate, ItemsSource or Layout clears every realized
        // element), and that nested clear already recycled it. Recycling it again would put it in a second pool, or
        // in the pool of the new ItemTemplate.
        return false;
    }

    // MoveOwnershipToElementFactory resets the index, which focus recovery below still needs.
    const int clearedIndex = virtInfo->Index();
    virtInfo->MoveOwnershipToElementFactory();

    // During creation of this object, we were the one setting the DataContext, so clear it now.
    if (virtInfo->MustClearDataContext())
    {
        if (const auto elementAsFE = element.try_as<winrt::FrameworkElement>())
        {
            elementAsFE.DataContext(nullptr);
        }
    }

    if (m_owner->ItemTemplateShim())
    {
        if (!m_ElementFactoryRecycleArgs)
        {
            // Create one.
            m_ElementFactoryRecycleArgs = tracker_ref<winrt::ElementFactoryRecycleArgs>(m_owner, winrt::ElementFactoryRecycleArgs());
        }

        auto context = m_ElementFactoryRecycleArgs.get();
        context.Element(element);
        // If we are recycling without owner, avoid setting Parent as the parent would be used
        // to set as owner during RecycleElement call.
        if (m_recycleWithoutOwner)
        {
            context.Parent(nullptr);
        }
        else
        {
            context.Parent(*m_owner);
        }

        m_owner->ItemTemplateShim().RecycleElement(context);

        context.Element(nullptr);
        context.Parent(nullptr);
    }
    else
    {
        // No ItemTemplate to recycle to, remove the element from the children collection.
        const auto children = m_owner->Children();
        unsigned int childIndex = 0;
        const bool found = children.IndexOf(element, childIndex);
        if (!found)
        {
            throw winrt::hresult_error(E_FAIL, L"ItemsRepeater's child not found in its Children collection.");
        }

        children.RemoveAt(childIndex);
    }

    m_phaser.StopPhasing(element, virtInfo);
    TryConsumePendingUnpinFocusedElement(element);
    if (m_lastFocusedElement == element)
    {
        // Focused element is going away. Remove the tracked last focused element
        // and pick a reasonable next focus if we can find one within the layout 
        // realized elements.
        MoveFocusFromClearedIndex(clearedIndex);
    }

    ITEMSREPEATER_TRACE_PERF_DBG(L"ElementCleared");
    return true;
}

void ViewManager::MoveFocusFromClearedIndex(int clearedIndex)
{
    winrt::UIElement focusedChild = nullptr;
    if (auto focusCandidate = FindFocusCandidate(clearedIndex, focusedChild))
    {
        winrt::FocusState focusState = winrt::FocusState::Programmatic;
        if (m_lastFocusedElement)
        {
            if (auto focusedAsControl = m_lastFocusedElement.try_as<winrt::Control>())
            {
                focusState = focusedAsControl.FocusState();
            }
        }

        // If the last focused element has focus, use its focus state, if not use programmatic.
        focusState = focusState == winrt::FocusState::Unfocused ? winrt::FocusState::Programmatic : focusState;

        // Since this focus change is due to the focused element getting recycled, don't activate the window.
        focusCandidate.as<winrt::IUIElementPrivate>().FocusNoActivate(focusState);

        m_lastFocusedElement.set(focusedChild);
        // Add pin to hold the focused element.
        if (!TryConsumePendingUnpinFocusedElement(focusedChild))
        {
            UpdatePin(focusedChild, true /* addPin */);
        }
    }
    else
    {
        // We could not find a candiate.
        m_lastFocusedElement.set(nullptr);
    }
}

winrt::Control ViewManager::FindFocusCandidate(int clearedIndex, winrt::UIElement& focusedChild)
{
    // Walk through all the children and find elements with index before and after the cleared index.
    // Note that during a delete the next element would now have the same index.
    int previousIndex = std::numeric_limits<int>::min();
    int nextIndex = std::numeric_limits<int>::max();
    winrt::UIElement nextElement = nullptr;
    winrt::UIElement previousElement = nullptr;
    auto children = m_owner->Children();
    for (unsigned i = 0u; i < children.Size(); ++i)
    {
        auto child = children.GetAt(i);
        auto virtInfo = ItemsRepeater::TryGetVirtualizationInfo(child);
        if (virtInfo && virtInfo->IsHeldByLayout())
        {
            const int currentIndex = virtInfo->Index();
            if (currentIndex < clearedIndex)
            {
                if (currentIndex > previousIndex)
                {
                    previousIndex = currentIndex;
                    previousElement = child;
                }
            }
            else if (currentIndex >= clearedIndex)
            {
                // Note that we use >= above because if we deleted the focused element, 
                // the next element would have the same index now.
                if (currentIndex < nextIndex)
                {
                    nextIndex = currentIndex;
                    nextElement = child;
                }
            }
        }
    }

    // Find the next element if one exists, if not use the previous element.
    // If the container itself is not focusable, find a descendent that is.
    winrt::Control focusCandidate = nullptr;
    if (nextElement)
    {
        focusedChild = nextElement.try_as<winrt::UIElement>();
        focusCandidate = nextElement.try_as<winrt::Control>();
        if (!focusCandidate)
        {
            if (auto firstFocus = winrt::FocusManager::FindFirstFocusableElement(nextElement))
            {
                focusCandidate = firstFocus.try_as<winrt::Control>();
            }
        }
    }

    if (!focusCandidate && previousElement)
    {
        focusedChild = previousElement.try_as<winrt::UIElement>();
        focusCandidate = previousElement.try_as<winrt::Control>();
        if (!focusCandidate)
        {
            if (auto lastFocus = winrt::FocusManager::FindLastFocusableElement(previousElement))
            {
                focusCandidate = lastFocus.try_as<winrt::Control>();
            }
        }
    }

    return focusCandidate;
}

int ViewManager::GetElementIndex(const winrt::com_ptr<VirtualizationInfo>& virtInfo)
{
    if (!virtInfo)
    {
        //Element is not a child of this ItemsRepeater.
        return -1;
    }

    return virtInfo->IsRealized() || virtInfo->IsInUniqueIdResetPool() ? virtInfo->Index() : -1;
}

void ViewManager::PrunePinnedElements()
{
    EnsureEventSubscriptions();

    // Go through pinned elements and make sure they still have
    // a reason to be pinned.
    for (size_t i = 0; i < m_pinnedPool.size(); ++i)
    {
        auto elementInfo = m_pinnedPool[i];
        auto virtInfo = elementInfo.VirtualizationInfo();

        MUX_ASSERT(virtInfo->Owner() == ElementOwner::PinnedPool);

        if (!virtInfo->IsPinned())
        {
#ifdef DBG
            if (VirtualizationInfo::GetLogItemIndex() == virtInfo->Index())
            {
                ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"Unpinned element removed from PinnedPool.", VirtualizationInfo::GetLogItemIndex());
            }
#endif // DBG

            m_pinnedPool.erase(m_pinnedPool.begin() + i);
            --i;

            // Pinning was the only thing keeping this element alive.
            ClearElementToElementFactory(elementInfo.PinnedElement());
        }
#ifdef DBG
        else if (VirtualizationInfo::GetLogItemIndex() == virtInfo->Index())
        {
            ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"Pinned element remains in PinnedPool.", VirtualizationInfo::GetLogItemIndex());
        }
#endif // DBG
    }
}

void ViewManager::UpdatePin(const winrt::UIElement& element, bool addPin)
{
    auto parent = CachedVisualTreeHelpers::GetParent(element);
    auto child = static_cast<winrt::DependencyObject>(element);

    while (parent)
    {
        if (auto repeater = parent.try_as<winrt::ItemsRepeater>())
        {
            auto virtInfo = ItemsRepeater::GetVirtualizationInfo(child.as<winrt::UIElement>());
            if (virtInfo->IsRealized())
            {
                if (addPin)
                {
                    virtInfo->AddPin();
                }
                else if (virtInfo->IsPinned())
                {
                    if (virtInfo->RemovePin() == 0)
                    {
                        // ElementFactory is invoked during the measure pass.
                        // We will clear the element then.
                        repeater.InvalidateMeasure();
                    }
                }
            }
        }

        child = parent;
        parent = CachedVisualTreeHelpers::GetParent(child);
    }
}

void ViewManager::OnItemsSourceChanged(const winrt::IInspectable&, const winrt::NotifyCollectionChangedEventArgs& args)
{
    // Note: For items that have been removed, the index will not be touched. It will hold
    // the old index before it was removed. It is not valid anymore.
    switch (args.Action())
    {
    case winrt::NotifyCollectionChangedAction::Add:
    {
        const auto newIndex = args.NewStartingIndex();
        const auto newCount = args.NewItems().Size();
        EnsureFirstLastRealizedIndices();
        if (newIndex <= m_lastRealizedElementIndexHeldByLayout)
        {
            m_lastRealizedElementIndexHeldByLayout += newCount;
            auto children = m_owner->Children();
            const auto childCount = children.Size();
            for (unsigned i = 0u; i < childCount; ++i)
            {
                const auto element = children.GetAt(i);
                const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
                const auto dataIndex = virtInfo->Index();

                if (virtInfo->IsRealized() && dataIndex >= newIndex)
                {
                    UpdateElementIndex(element, virtInfo, dataIndex + newCount);
                }
            }
        }
        else
        {
            // Indices held by layout are not affected
            // We could still have items in the pinned elements that need updates. This is usually a very small vector.
            for (size_t i = 0; i < m_pinnedPool.size(); ++i)
            {
                const auto elementInfo = m_pinnedPool[i];
                const auto virtInfo = elementInfo.VirtualizationInfo();
                const auto dataIndex = virtInfo->Index();

                if (virtInfo->IsRealized() && dataIndex >= newIndex)
                {
                    auto element = elementInfo.PinnedElement();
                    UpdateElementIndex(element, virtInfo, dataIndex + newCount);
                }
            }
        }
        break;
    }

    case winrt::NotifyCollectionChangedAction::Replace:
    {
        // Requirement: oldStartIndex == newStartIndex. It is not a replace if this is not true.
        // Two cases here for virtualizing layouts. They are notified through OnItemsChangedCore: StackLayout,
        // UniformGridLayout and FlowLayout recycle the replaced elements there (ElementManager), while the base
        // VirtualizingLayout implementation only invalidates measure. Non-virtualizing layouts are handled in
        // OnItemsReplacedForNonVirtualizingLayout.
        // case 1: oldCount == newCount 
        //         indices are not affected. nothing to do here.  
        // case 2: oldCount != newCount
        //         Replaced with less or more items. This is like an insert or remove
        //         depending on the counts.
        const auto oldStartIndex = args.OldStartingIndex();
        const auto newStartingIndex = args.NewStartingIndex();
        const auto oldCount = static_cast<int>(args.OldItems().Size());
        const auto newCount = static_cast<int>(args.NewItems().Size());
        if (oldStartIndex != newStartingIndex)
        {
            throw winrt::hresult_error(E_FAIL, L"Replace is only allowed with OldStartingIndex equals to NewStartingIndex.");
        }

        if (oldCount == 0)
        {
            throw winrt::hresult_error(E_FAIL, L"Replace notification with args.OldItemsCount value of 0 is not allowed. Use Insert action instead.");
        }

        if (newCount == 0)
        {
            throw winrt::hresult_error(E_FAIL, L"Replace notification with args.NewItemCount value of 0 is not allowed. Use Remove action instead.");
        }

        const int countChange = newCount - oldCount;
        const auto layout = m_owner->Layout();
        if (layout && layout.try_as<winrt::NonVirtualizingLayout>())
        {
            // A NonVirtualizingLayout is not notified of collection changes and finds its elements by index only,
            // so the elements of the replaced items are retired here.
            OnItemsReplacedForNonVirtualizingLayout(oldStartIndex, oldCount, newCount);
        }
        else if (countChange != 0)
        {
            // countChange > 0 : countChange items were added
            // countChange < 0 : -countChange  items were removed
            const auto children = m_owner->Children();
            for (unsigned i = 0u; i < children.Size(); ++i)
            {
                const auto element = children.GetAt(i);
                const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
                const auto dataIndex = virtInfo->Index();

                if (virtInfo->IsRealized())
                {
                    if (dataIndex >= oldStartIndex + oldCount)
                    {
                        UpdateElementIndex(element, virtInfo, dataIndex + countChange);
                    }
                }
            }

            // The children are already shifted; rebuild the range from them on the next lookup.
            InvalidateRealizedIndicesHeldByLayout();
        }
        break;
    }

    case winrt::NotifyCollectionChangedAction::Remove:
    {
        const auto oldStartIndex = args.OldStartingIndex();
        const auto oldCount = static_cast<int>(args.OldItems().Size());
        const auto children = m_owner->Children();
        for (unsigned i = 0u; i < children.Size(); ++i)
        {
            const auto element = children.GetAt(i);
            const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
            const auto dataIndex = virtInfo->Index();

            if (virtInfo->IsRealized())
            {
                if (virtInfo->AutoRecycleCandidate() && oldStartIndex <= dataIndex && dataIndex < oldStartIndex + oldCount)
                {
                    // If we are doing the mapping, remove the element who's data was removed.
                    m_owner->ClearElementImpl(element);
                }
                else if (dataIndex >= (oldStartIndex + oldCount))
                {
                    UpdateElementIndex(element, virtInfo, dataIndex - oldCount);
                }
            }
        }

        InvalidateRealizedIndicesHeldByLayout();
        break;
    }

    case winrt::NotifyCollectionChangedAction::Reset:
        // If we get multiple resets back to back before
        // running layout, we dont have to clear all the elements again.         
        if (!m_isDataSourceStableResetPending)
        {
            // There should be no elements in the reset pool at this time.
            MUX_ASSERT(m_resetPool.IsEmpty());

            if (m_owner->ItemsSourceView().HasKeyIndexMapping())
            {
                m_isDataSourceStableResetPending = true;
            }

            // Walk through all the elements and make sure they are cleared, they will go into
            // the stable id reset pool.
            auto children = m_owner->Children();
            for (unsigned i = 0u; i < children.Size(); ++i)
            {
                auto element = children.GetAt(i);
                auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
                if (virtInfo->IsRealized() && virtInfo->AutoRecycleCandidate())
                {
                    m_owner->ClearElementImpl(element);
                }
            }
        }

        InvalidateRealizedIndicesHeldByLayout();

        break;

    case winrt::NotifyCollectionChangedAction::Move:
        break;
    }
}

// A NonVirtualizingLayout reads its elements by index (GetElementIfAlreadyHeldByLayout), so after a Replace it would
// keep getting the elements of the old items. Retire them, and move the following elements when the count changed.
void ViewManager::OnItemsReplacedForNonVirtualizingLayout(int startIndex, int oldCount, int newCount)
{
    const int oldEndIndex = startIndex + oldCount;
    const int countChange = newCount - oldCount;
    const auto children = m_owner->Children();

    // Elements held by the layout for the replaced items. Elements with the animator are left to it. Elements in the
    // pinned pool are not retired either: a pinned element keeps its index and shows the old item, and a layout that
    // asks for that index again gets it back from the pinned pool (a known limitation, as for Remove).
    std::vector<winrt::UIElement> replacedElements;
    for (unsigned i = 0u; i < children.Size(); ++i)
    {
        const auto element = children.GetAt(i);
        const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
        const int dataIndex = virtInfo->Index();
        if (virtInfo->IsHeldByLayout() && startIndex <= dataIndex && dataIndex < oldEndIndex)
        {
            replacedElements.push_back(element);
        }
    }

    // An element can itself be one of the new items (for example items[i] = items[i] with UIElement items, or
    // RadioButton items in RadioButtons). Such an element is kept and moved to its new index: clearing it would
    // recycle it while it is realized again for the new item. The new items are read from the source, because
    // NewItems only holds placeholders for IObservableVector sources, and only up to the end of the source.
    std::vector<std::pair<winrt::UIElement, int>> reusedElements;
    if (!replacedElements.empty())
    {
        std::vector<winrt::IUnknown> newElementItems;
        std::unordered_map<void*, int> newElementItemOffsets;
        const auto itemsSourceView = m_owner->ItemsSourceView();
        const int newItemsInSource = std::max(0, std::min(newCount, itemsSourceView.Count() - startIndex));
        for (int offset = 0; offset < newItemsInSource; ++offset)
        {
            if (const auto item = itemsSourceView.GetAt(startIndex + offset).try_as<winrt::UIElement>())
            {
                const auto itemIdentity = item.as<winrt::IUnknown>();
                newElementItemOffsets.emplace(winrt::get_abi(itemIdentity), offset);
                newElementItems.push_back(itemIdentity);
            }
        }

        if (!newElementItemOffsets.empty())
        {
            auto replacedEnd = std::remove_if(replacedElements.begin(), replacedElements.end(),
                [&](const winrt::UIElement& element)
                {
                    const auto found = newElementItemOffsets.find(winrt::get_abi(element.as<winrt::IUnknown>()));
                    if (found != newElementItemOffsets.end())
                    {
                        reusedElements.emplace_back(element, startIndex + found->second);
                        return true;
                    }
                    return false;
                });
            replacedElements.erase(replacedEnd, replacedElements.end());
        }
    }

    // Clear every replaced element before any index changes, so that handlers of ElementIndexChanged never find a
    // replaced element at an index that a moved element now uses. A handler of the events raised while clearing can
    // itself clear elements (for example by setting ItemTemplate, ItemsSource or Layout), so each element is checked
    // again right before it is cleared.
    // The focused element is cleared last, so that focus moves once, past the replaced range, instead of moving to
    // another replaced element that is cleared next.
    if (const auto lastFocusedElement = m_lastFocusedElement.get())
    {
        std::stable_partition(replacedElements.begin(), replacedElements.end(),
            [&lastFocusedElement](const winrt::UIElement& element) { return element != lastFocusedElement; });
    }

    for (const auto& element : replacedElements)
    {
        const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
        const int dataIndex = virtInfo->Index();
        if (virtInfo->IsHeldByLayout() && startIndex <= dataIndex && dataIndex < oldEndIndex)
        {
            m_owner->ClearElementImpl(element);
        }
    }

    // Move the kept elements within the replaced range and the following elements past it. In this order, an index
    // that an ElementIndexChanged handler looks up resolves to the element that just moved there.
    const auto updateReusedElements = [this, &reusedElements]()
    {
        for (const auto& [element, newIndex] : reusedElements)
        {
            const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
            if (virtInfo->IsHeldByLayout())
            {
                UpdateElementIndex(element, virtInfo, newIndex);
            }
        }
    };

    if (countChange < 0)
    {
        updateReusedElements();
    }

    if (countChange != 0)
    {
        for (unsigned i = 0u; i < children.Size(); ++i)
        {
            const auto element = children.GetAt(i);
            const auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
            const int dataIndex = virtInfo->Index();
            if (virtInfo->IsRealized() && dataIndex >= oldEndIndex)
            {
                UpdateElementIndex(element, virtInfo, dataIndex + countChange);
            }
        }
    }

    if (countChange >= 0)
    {
        updateReusedElements();
    }

    // The next lookup recomputes the range from all children. Lookups of a NonVirtualizingLayout are never forced,
    // so the range is rebuilt from every element the layout holds.
    InvalidateRealizedIndicesHeldByLayout();
}

void ViewManager::EnsureFirstLastRealizedIndices()
{
    if (m_firstRealizedElementIndexHeldByLayout == FirstRealizedElementIndexDefault)
    {
        // This will ensure that the indexes are updated.
        auto element = GetElementIfAlreadyHeldByLayout(0);
    }
}

void ViewManager::OnLayoutChanging()
{
    // FocusManager updates GetFocusedElement synchronously while GotFocus/LostFocus
    // are delivered asynchronously. Subscribe to focus events and pin any newly
    // synchronously focused realized child before OnLayoutChanged clears elements,
    // while retaining m_lastFocusedElement's pin until queued focus work completes
    // or UniqueIdResetPool reuse finishes.
    EnsureEventSubscriptions();
    PinFocusedElementForLayoutChange();

    if (m_owner->ItemsSourceView() &&
        m_owner->ItemsSourceView().HasKeyIndexMapping())
    {
        m_isDataSourceStableResetPending = true;
    }
}

void ViewManager::OnOwnerArranged()
{
    if (m_isDataSourceStableResetPending)
    {
        m_isDataSourceStableResetPending = false;

        for (auto& entry : m_resetPool)
        {
            // TODO: Task 14204306: ItemsRepeater: Find better focus candidate when focused element is deleted in the ItemsSource.
            // Focused element is getting cleared. Need to figure out semantics on where
            // focus should go when the focused element is removed from the data collection.
            ClearElement(entry.second.get(), true /* isClearedDueToCollectionChange */);
        }

        m_resetPool.Clear();

        // Flush the realized indices once the stable reset pool is cleared to start fresh.
        InvalidateRealizedIndicesHeldByLayout();
    }
}

#pragma region GetElement providers

// We optimize for the case where index is not realized to return null as quickly as we can.
// Flow layouts manage containers on their own and will never ask for an index that is already realized.
// If an index that is realized is requested by the layout, we unfortunately have to walk the
// children. Not ideal, but a reasonable default to provide consistent behavior between virtualizing
// and non-virtualizing hosts.
winrt::UIElement ViewManager::GetElementIfAlreadyHeldByLayout(int index)
{
    winrt::UIElement element = nullptr;

    const bool cachedFirstLastIndicesInvalid = m_firstRealizedElementIndexHeldByLayout == FirstRealizedElementIndexDefault;
    MUX_ASSERT(!cachedFirstLastIndicesInvalid || m_lastRealizedElementIndexHeldByLayout == LastRealizedElementIndexDefault);

    const bool isRequestedIndexInRealizedRange = (m_firstRealizedElementIndexHeldByLayout <= index && index <= m_lastRealizedElementIndexHeldByLayout);

    if (cachedFirstLastIndicesInvalid || isRequestedIndexInRealizedRange)
    {
        // Both First and Last indices need to be valid or default.
        MUX_ASSERT((m_firstRealizedElementIndexHeldByLayout == FirstRealizedElementIndexDefault && m_lastRealizedElementIndexHeldByLayout == LastRealizedElementIndexDefault) ||
            (m_firstRealizedElementIndexHeldByLayout != FirstRealizedElementIndexDefault && m_lastRealizedElementIndexHeldByLayout != LastRealizedElementIndexDefault));

        auto children = m_owner->Children();
        for (unsigned i = 0u; i < children.Size(); ++i)
        {
            auto child = children.GetAt(i);
            auto virtInfo = ItemsRepeater::TryGetVirtualizationInfo(child);
            if (virtInfo && virtInfo->IsHeldByLayout())
            {
                // Only give back elements held by layout. If someone else is holding it, they will be served by other methods.
                const int childIndex = virtInfo->Index();
                m_firstRealizedElementIndexHeldByLayout = std::min(m_firstRealizedElementIndexHeldByLayout, childIndex);
                m_lastRealizedElementIndexHeldByLayout = std::max(m_lastRealizedElementIndexHeldByLayout, childIndex);
                if (virtInfo->Index() == index)
                {
                    element = child;
                    // If we have valid first/last indices, we don't have to walk the rest, but if we 
                    // do not, then we keep walking through the entire children collection to get accurate
                    // indices once.
                    if (!cachedFirstLastIndicesInvalid)
                    {
                        break;
                    }
                }
            }
        }
    }

    return element;
}

winrt::UIElement ViewManager::GetElementFromUniqueIdResetPool(int index)
{
    winrt::UIElement element = nullptr;
    // See if you can get it from the reset pool.
    if (m_isDataSourceStableResetPending)
    {
        element = m_resetPool.Remove(index);
        if (element)
        {
            // Make sure that the index is updated to the current one
            auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
            virtInfo->MoveOwnershipToLayoutFromUniqueIdResetPool();
            UpdateElementIndex(element, virtInfo, index);

            UpdateRealizedIndicesHeldByLayout(index);
            ReleasePendingUnpinFocusedElementAfterResetPool(element);
        }
    }

#ifdef DBG
    if (VirtualizationInfo::GetLogItemIndex() == index)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_PTR_INT, METH_NAME, this, winrt::get_abi(element), VirtualizationInfo::GetLogItemIndex());
    }
#endif // DBG

    return element;
}

winrt::UIElement ViewManager::GetElementFromPinnedElements(int index)
{
    winrt::UIElement element = nullptr;

    // See if you can find something among the pinned elements.
    for (size_t i = 0; i < m_pinnedPool.size(); ++i)
    {
        auto elementInfo = m_pinnedPool[i];
        auto virtInfo = elementInfo.VirtualizationInfo();

        if (virtInfo->Index() == index)
        {
#ifdef DBG
            if (VirtualizationInfo::GetLogItemIndex() == index)
            {
                ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"Element removed from PinnedPool.", index);
            }
#endif // DBG

            m_pinnedPool.erase(m_pinnedPool.begin() + i);
            element = elementInfo.PinnedElement();
            elementInfo.VirtualizationInfo()->MoveOwnershipToLayoutFromPinnedPool();

            UpdateRealizedIndicesHeldByLayout(index);
            break;
        }
    }

#ifdef DBG
    if (VirtualizationInfo::GetLogItemIndex() == index)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_PTR_INT, METH_NAME, this, winrt::get_abi(element), index);
    }
#endif // DBG

    return element;
}

// There are several cases handled here with respect to which element gets returned and when DataContext is modified.
//
// 1. If there is no ItemTemplate:
//    1.1 If data is a UIElement -> the data is returned
//    1.2 If data is not a UIElement -> a default DataTemplate is used to fetch element and DataContext is set to data**
//
// 2. If there is an ItemTemplate:
//    2.1 If data is not a FrameworkElement -> Element is fetched from ElementFactory and DataContext is set to the data**
//    2.2 If data is a FrameworkElement:
//        2.2.1 If Element returned by the ElementFactory is the same as the data -> Element (a.k.a. data) is returned as is
//        2.2.2 If Element returned by the ElementFactory is not the same as the data
//                 -> Element that is fetched from the ElementFactory is returned and
//                    DataContext is set to the data's DataContext (if it exists), otherwise it is set to the data itself**
//
// **data context is set only if no x:Bind was used. ie. No data template component on the root.
winrt::UIElement ViewManager::GetElementFromElementFactory(int index)
{
    // The view generator is the provider of last resort.
    auto const data = m_owner->ItemsSourceView().GetAt(index);

    auto const element = [this, data, index, providedElementFactory = m_owner->ItemTemplateShim()]()
    {
        if (!providedElementFactory)
        {
            if (auto const dataAsElement = data.try_as<winrt::UIElement>())
            {
                return dataAsElement;
            }
        }

        auto const elementFactory = [this, providedElementFactory]()
        {
            if (!providedElementFactory)
            {
                // If no ItemTemplate was provided, use a default
                auto const factory = winrt::XamlReader::Load(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}'/></DataTemplate>").as<winrt::DataTemplate>();
                m_owner->ItemTemplate(factory);
                return m_owner->ItemTemplateShim();
            }
            return providedElementFactory;
        }();

        auto const args = [this]()
        {
            if (!m_ElementFactoryGetArgs)
            {
                m_ElementFactoryGetArgs = tracker_ref<winrt::ElementFactoryGetArgs>(m_owner, winrt::ElementFactoryGetArgs());
            }
            return m_ElementFactoryGetArgs.get();
        }();

        auto scopeGuard = gsl::finally([args]()
            {
                args.Data(nullptr);
                args.Parent(nullptr);
            });

        args.Data(data);
        args.Parent(*m_owner);
        RepeaterTestHooks::SetElementFactoryElementIndex(index);

        return elementFactory.GetElement(args);
    }();

    auto virtInfo = ItemsRepeater::TryGetVirtualizationInfo(element);
    if (!virtInfo)
    {
        virtInfo = ItemsRepeater::CreateAndInitializeVirtualizationInfo(element);
        ITEMSREPEATER_TRACE_PERF_DBG(L"ElementCreated");
    }
    else
    {
        // View obtained from ElementFactory already has a VirtualizationInfo attached to it
        // which means that the element has been recycled and not created from scratch.
        ITEMSREPEATER_TRACE_PERF_DBG(L"ElementRecycled");
    }
    // Clear flag
    virtInfo->MustClearDataContext(false);

    if (data != element)
    {
        // Prepare the element
        // If we are phasing, run phase 0 before setting DataContext. If phase 0 is not 
        // run before setting DataContext, when setting DataContext all the phases will be
        // run in the OnDataContextChanged handler in code generated by the xaml compiler (code-gen).
        if (auto extension = CachedVisualTreeHelpers::GetDataTemplateComponent(element))
        {
            // Clear out old data. 
            extension.Recycle();
            int nextPhase = VirtualizationInfo::PhaseReachedEnd;
            // Run Phase 0
            extension.ProcessBindings(data, index, 0 /* currentPhase */, nextPhase);

            // Setup phasing information, so that Phaser can pick up any pending phases left.
            // Update phase on virtInfo. Set data and templateComponent only if x:Phase was used.
            virtInfo->UpdatePhasingInfo(nextPhase, nextPhase > 0 ? data : nullptr, nextPhase > 0 ? extension : nullptr);
        }
        else if (auto elementAsFE = element.try_as<winrt::FrameworkElement>())
        {
            // Set data context only if no x:Bind was used. ie. No data template component on the root.
            // If the passed in data is a UIElement and is different from the element returned by 
            // the template factory then we need to propagate the DataContext.
            // Otherwise just set the DataContext on the element as the data.
            auto const elementDataContext = [data]()
            {
                if (auto const dataAsElement = data.try_as<winrt::FrameworkElement>())
                {
                    if (auto const dataDataContext = dataAsElement.DataContext())
                    {
                        return dataDataContext;
                    }
                }
                return data;
            }();

            elementAsFE.DataContext(elementDataContext);
            virtInfo->MustClearDataContext(true);
        }
        else
        {
            MUX_ASSERT(L"Element returned by factory is not a FrameworkElement!");
        }
    }

    virtInfo->MoveOwnershipToLayoutFromElementFactory(
        index,
        /* uniqueId: */
        m_owner->ItemsSourceView().HasKeyIndexMapping() ?
        m_owner->ItemsSourceView().KeyFromIndex(index) :
        winrt::hstring{});

    // The view generator is the only provider that prepares the element.
    auto repeater = m_owner;

    // Add the element to the children collection here before raising OnElementPrepared so 
    // that handlers can walk up the tree in case they want to find their IndexPath in the 
    // nested case.
    auto children = repeater->Children();
    if (CachedVisualTreeHelpers::GetParent(element) != static_cast<winrt::DependencyObject>(*repeater))
    {
        children.Append(element);
    }
    
    repeater->TransitionManager().OnElementPrepared(element);

    repeater->OnElementPrepared(element, index);

    if (data != element)
    {
        m_phaser.PhaseElement(element, virtInfo);
    }

    UpdateRealizedIndicesHeldByLayout(index);

#ifdef DBG
    if (VirtualizationInfo::GetLogItemIndex() == index)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_PTR_INT, METH_NAME, this, winrt::get_abi(element), index);
    }
#endif // DBG

    return element;
}

#pragma endregion

#pragma region ClearElement handlers

bool ViewManager::ClearElementToUniqueIdResetPool(const winrt::UIElement& element, const winrt::com_ptr<VirtualizationInfo>& virtInfo)
{
    if (m_isDataSourceStableResetPending)
    {
        m_resetPool.Add(element);
        virtInfo->MoveOwnershipToUniqueIdResetPoolFromLayout();
    }

    return m_isDataSourceStableResetPending;
}

bool ViewManager::ClearElementToAnimator(const winrt::UIElement& element, const winrt::com_ptr<VirtualizationInfo>& virtInfo)
{
    const bool cleared = m_owner->TransitionManager().ClearElement(element);
    if (cleared)
    {
        const int clearedIndex = virtInfo->Index();
        virtInfo->MoveOwnershipToAnimator();
        TryConsumePendingUnpinFocusedElement(element);
        if (m_lastFocusedElement == element)
        {
            // Focused element is going away. Remove the tracked last focused element
            // and pick a reasonable next focus if we can find one within the layout 
            // realized elements.
            MoveFocusFromClearedIndex(clearedIndex);
        }

    }
    return cleared;
}

bool ViewManager::ClearElementToPinnedPool(const winrt::UIElement& element, const winrt::com_ptr<VirtualizationInfo>& virtInfo, bool isClearedDueToCollectionChange)
{
    const bool isInPinnedPool = virtInfo->IsInPinnedPool(); 
    const bool moveToPinnedPool =
        !isClearedDueToCollectionChange && virtInfo->IsPinned() && !isInPinnedPool;

    if (moveToPinnedPool)
    {
#ifdef DBG
        if (VirtualizationInfo::GetLogItemIndex() == virtInfo->Index())
        {
            ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"Element added to PinnedPool.", VirtualizationInfo::GetLogItemIndex());
        }
#endif // DBG

#ifdef DBG
        for (size_t i = 0; i < m_pinnedPool.size(); ++i)
        {
            MUX_ASSERT(m_pinnedPool[i].PinnedElement() != element);
        }
#endif
        m_pinnedPool.push_back(PinnedElementInfo(m_owner, element));
        virtInfo->MoveOwnershipToPinnedPool();
    }

    // Element is already in pinnedPool or is moved to pinnedPool. Both mean element is cleared.
    return isInPinnedPool || moveToPinnedPool;
}

#pragma endregion

winrt::UIElement ViewManager::GetFocusedElement() const
{
    auto owner = static_cast<winrt::UIElement>(*m_owner);
    winrt::DependencyObject child = nullptr;

    auto xamlRoot = owner.XamlRoot();
    if (xamlRoot)
    {
        child = winrt::FocusManager::GetFocusedElement(xamlRoot).as<winrt::DependencyObject>();
    }

    if (child)
    {
        auto parent = CachedVisualTreeHelpers::GetParent(child);

        // Find out if the focused element belongs to one of our direct
        // children.
        while (parent)
        {
            auto repeater = parent.try_as<winrt::ItemsRepeater>();
            if (repeater)
            {
                auto element = child.as<winrt::UIElement>();
                auto virtInfo = ItemsRepeater::GetVirtualizationInfo(element);
                if (repeater == owner &&
                    (virtInfo->IsRealized() || (virtInfo->IsInUniqueIdResetPool() && m_lastFocusedElement == element)))
                {
                    return element;
                }

                break;
            }

            child = parent;
            parent = CachedVisualTreeHelpers::GetParent(child);
        }
    }

    return nullptr;
}

void ViewManager::PinFocusedElementForLayoutChange()
{
    const auto focusedElement = GetFocusedElement();
    if (!focusedElement || m_lastFocusedElement == focusedElement)
    {
        return;
    }

    // Retain the previous tracked element's pin until queued LostFocus/GotFocus runs
    // so we do not drop a group pin before an inner repeater's GotFocus or clear a
    // container's DataContext before a pending LostFocus binding commit.
    if (m_lastFocusedElement)
    {
        m_pendingUnpinFocusedElements.push_back({ tracker_ref<winrt::UIElement>(m_owner, m_lastFocusedElement.get()), true /* AwaitingFocusEvent */ });
    }

    if (!TryConsumePendingUnpinFocusedElement(focusedElement))
    {
        UpdatePin(focusedElement, true /* addPin */);
    }

    m_lastFocusedElement.set(focusedElement);
}

void ViewManager::ReleasePendingUnpinFocusedElements(const winrt::UIElement& keepElement)
{
    for (auto it = m_pendingUnpinFocusedElements.begin(); it != m_pendingUnpinFocusedElements.end(); )
    {
        const auto pendingElement = it->Element.get();
        if (pendingElement == keepElement)
        {
            ++it;
            continue;
        }

        const auto virtInfo = ItemsRepeater::TryGetVirtualizationInfo(pendingElement);
        if (virtInfo && virtInfo->IsInUniqueIdResetPool())
        {
            // Focus has left this element, but UpdatePin skips UniqueIdResetPool; mark it
            // ready to unpin once it leaves the reset pool.
            it->AwaitingFocusEvent = false;
            ++it;
            continue;
        }

        it = m_pendingUnpinFocusedElements.erase(it);
        if (virtInfo && virtInfo->IsRealized())
        {
            UpdatePin(pendingElement, false /* addPin */);
        }
    }
}

void ViewManager::ReleasePendingUnpinFocusedElementAfterResetPool(const winrt::UIElement& element)
{
    for (auto it = m_pendingUnpinFocusedElements.begin(); it != m_pendingUnpinFocusedElements.end(); ++it)
    {
        if (it->Element.get() == element)
        {
            if (!it->AwaitingFocusEvent)
            {
                if (GetFocusedElement() == element)
                {
                    if (!m_lastFocusedElement)
                    {
                        m_pendingUnpinFocusedElements.erase(it);
                        m_lastFocusedElement.set(element);
                    }
                }
                else
                {
                    m_pendingUnpinFocusedElements.erase(it);
                    UpdatePin(element, false /* addPin */);
                }
            }
            break;
        }
    }
}

bool ViewManager::TryConsumePendingUnpinFocusedElement(const winrt::UIElement& element)
{
    for (auto it = m_pendingUnpinFocusedElements.begin(); it != m_pendingUnpinFocusedElements.end(); ++it)
    {
        if (it->Element.get() == element)
        {
            m_pendingUnpinFocusedElements.erase(it);
            return true;
        }
    }

    return false;
}

void ViewManager::UpdateFocusedElement()
{
    const auto focusedElement = GetFocusedElement();

    ReleasePendingUnpinFocusedElements(focusedElement);

    // If the focused element has changed,
    // we need to unpin the old one and pin the new one.
    if (m_lastFocusedElement != focusedElement)
    {
        if (m_lastFocusedElement)
        {
            const auto oldFocused = m_lastFocusedElement.get();
            const auto oldVirtInfo = ItemsRepeater::TryGetVirtualizationInfo(oldFocused);
            if (oldVirtInfo && oldVirtInfo->IsInUniqueIdResetPool())
            {
                // UpdatePin skips elements in UniqueIdResetPool; retain tracking until the
                // element leaves the reset pool so keyed reuse cannot leak its focus pin.
                m_pendingUnpinFocusedElements.push_back({ tracker_ref<winrt::UIElement>(m_owner, oldFocused), false /* AwaitingFocusEvent */ });
            }
            else
            {
                UpdatePin(oldFocused, false /* addPin */);
            }
        }

        if (focusedElement && !TryConsumePendingUnpinFocusedElement(focusedElement))
        {
            UpdatePin(focusedElement, true /* addPin */);
        }

        m_lastFocusedElement.set(focusedElement);
    }
}

void ViewManager::OnFocusChanged(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    UpdateFocusedElement();
}

void ViewManager::EnsureEventSubscriptions()
{
    if (!m_gotFocus)
    {
        MUX_ASSERT(!m_lostFocus);
        m_gotFocus = m_owner->GotFocus(winrt::auto_revoke, { this, &ViewManager::OnFocusChanged });
        m_lostFocus = m_owner->LostFocus(winrt::auto_revoke, { this, &ViewManager::OnFocusChanged });
    }
}

void ViewManager::UpdateElementIndex(const winrt::UIElement& element, const winrt::com_ptr<VirtualizationInfo>& virtInfo, int index)
{
    const auto oldIndex = virtInfo->Index();
    if (oldIndex != index)
    {
        virtInfo->UpdateIndex(index);
        m_owner->OnElementIndexChanged(element, oldIndex, index);
    }
}

void ViewManager::UpdateRealizedIndicesHeldByLayout(int index)
{
    // Widen only a known range: starting one at this index could hide other held elements; unknown is computed lazily.
    if (m_firstRealizedElementIndexHeldByLayout != FirstRealizedElementIndexDefault)
    {
        m_firstRealizedElementIndexHeldByLayout = std::min(m_firstRealizedElementIndexHeldByLayout, index);
        m_lastRealizedElementIndexHeldByLayout = std::max(m_lastRealizedElementIndexHeldByLayout, index);
    }
}

void ViewManager::InvalidateRealizedIndicesHeldByLayout()
{
    m_firstRealizedElementIndexHeldByLayout = FirstRealizedElementIndexDefault;
    m_lastRealizedElementIndexHeldByLayout = LastRealizedElementIndexDefault;
}

ViewManager::PinnedElementInfo::PinnedElementInfo(const ITrackerHandleManager* owner, const winrt::UIElement& element) :
    m_pinnedElement(owner, element),
    m_virtInfo(owner, ItemsRepeater::GetVirtualizationInfo(element))
{
    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_INT, METH_NAME, this, m_virtInfo.get()->Index());
}
