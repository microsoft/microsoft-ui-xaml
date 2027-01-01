// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "NavigationViewItemBase.h"
#include "NavigationView.h"
#include "IndexPath.h"
#include "ItemsRepeater.common.h"
#include "RecyclePool.h"

NavigationViewItemBase::NavigationViewItemBase()
{
    Loaded({ this, &NavigationViewItemBase::OnLoaded });
}

void NavigationViewItemBase::OnApplyTemplate()
{
    __super::OnApplyTemplate();
}

void NavigationViewItemBase::OnLoaded(winrt::IInspectable const&, winrt::RoutedEventArgs const&)
{
    // If the NavViewItem is not prepared in an ItemPresenter it will be missing a reference to NavigationView, so adding that here.
    if (!m_navigationView.get())
    {
        SetNavigationViewParent(SharedHelpers::GetAncestorOfType<winrt::NavigationView>(*this));
    }
    else if (!IsInNavigationViewOwnedRepeater())
    {
        // The item may have been moved to a different NavigationView. Keep the current reference if no ancestor is found
        // (for example when the item is hosted in a popup).
        if (auto const navigationView = SharedHelpers::GetAncestorOfType<winrt::NavigationView>(*this))
        {
            SetNavigationViewParent(navigationView);
        }
    }
}

NavigationViewRepeaterPosition NavigationViewItemBase::Position() const
{
    return m_position;
}

void NavigationViewItemBase::Position(NavigationViewRepeaterPosition value)
{
    if (m_position != value)
    {
        m_position = value;
        OnNavigationViewItemBasePositionChanged();
    }
}

winrt::NavigationView NavigationViewItemBase::GetNavigationView() const
{
    return m_navigationView.get();
}

void NavigationViewItemBase::Depth(int depth)
{
    if (m_depth != depth)
    {
        m_depth = depth;
        OnNavigationViewItemBaseDepthChanged();
    }
}

int NavigationViewItemBase::Depth() const
{
    return m_depth;
}

bool NavigationViewItemBase::IsSelectedSetForCurrentItem() const
{
    if (m_isSelectedSetForCurrentItem)
    {
        return true;
    }
    winrt::NavigationViewItemBase const thisAsItem = *this;
    return thisAsItem.GetBindingExpression(winrt::NavigationViewItemBase::IsSelectedProperty()) != nullptr;
}

winrt::SplitView NavigationViewItemBase::GetSplitView() const
{
    winrt::SplitView splitView{ nullptr };
    auto navigationView = GetNavigationView();
    if (navigationView)
    {
        splitView = winrt::get_self<NavigationView>(navigationView)->GetSplitView();
    }
    return splitView;
}

void NavigationViewItemBase::SetNavigationViewParent(winrt::NavigationView const& navigationView)
{
    m_navigationView = winrt::make_weak(navigationView);
    OnNavigationViewItemBaseParentChanged();
}

void NavigationViewItemBase::SetNavigationViewParentForItems(const winrt::IInspectable& items, const winrt::NavigationView& navigationView)
{
    for (auto const& menuItem : GetMenuItems(items))
    {
        if (auto const item = menuItem.try_as<winrt::NavigationViewItemBase>())
        {
            auto const itemImpl = winrt::get_self<NavigationViewItemBase>(item);
            // Done here, before the repeaters realize these items, so other data can't take the container first.
            itemImpl->MarkAsAppItem();
            // An item that already has this owner has propagated it to its children, so only new items are walked.
            if (itemImpl->GetNavigationView() != navigationView)
            {
                itemImpl->SetNavigationViewParent(navigationView);
            }
        }
    }
}

void NavigationViewItemBase::MarkAsAppItem()
{
    if (m_isAppItem)
    {
        return;
    }
    m_isAppItem = true;
    m_createdByNavigationViewItemsFactory = false;

    winrt::NavigationViewItemBase const thisAsItem = *this;
    if (auto const originTemplate = RecyclePool::GetOriginTemplate(thisAsItem))
    {
        if (auto const recyclePool = RecyclePool::GetPoolInstance(originTemplate))
        {
            winrt::get_self<RecyclePool>(recyclePool)->RemoveElement(thisAsItem);
        }
    }
}

// Vectors are read directly because each new ItemsSourceView subscribes to, and later unsubscribes from, its source.
std::vector<winrt::IInspectable> NavigationViewItemBase::GetMenuItems(const winrt::IInspectable& items)
{
    std::vector<winrt::IInspectable> menuItems;
    if (auto const vector = items.try_as<winrt::IVector<winrt::IInspectable>>())
    {
        auto const size = vector.Size();
        menuItems.reserve(size);
        for (uint32_t i = 0; i < size; i++)
        {
            menuItems.push_back(vector.GetAt(i));
        }
    }
    else if (items)
    {
        auto itemsSourceView = items.try_as<winrt::ItemsSourceView>();
        if (!itemsSourceView)
        {
            itemsSourceView = winrt::ItemsSourceView(items);
        }
        menuItems.reserve(itemsSourceView.Count());
        for (int i = 0; i < itemsSourceView.Count(); i++)
        {
            menuItems.push_back(itemsSourceView.GetAt(i));
        }
    }
    return menuItems;
}

void NavigationViewItemBase::OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (args.Property() == s_IsSelectedProperty)
    {
        OnNavigationViewItemBaseIsSelectedChanged();
    }
}
