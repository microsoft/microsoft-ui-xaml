// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "NavigationViewItemBase.h"
#include "NavigationView.h"
#include "IndexPath.h"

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
    auto const previousOwner = GetNavigationView();
    if (!previousOwner || !IsInNavigationViewOwnedRepeater())
    {
        auto const navigationView = SharedHelpers::GetAncestorOfType<winrt::NavigationView>(*this);
        // Keep the logical parent for popup content, but don't share animations with a former visual host.
        if (!previousOwner || navigationView)
        {
            SetNavigationViewParent(navigationView);
        }
        UpdateHeaderAnimation(navigationView);
    }
}

void NavigationViewItemBase::AttachHeaderAnimation()
{
    // Prepared items can be in an overflow flyout, outside the owner's visual tree.
    auto const owner = IsInNavigationViewOwnedRepeater() ?
        GetNavigationView() : SharedHelpers::GetAncestorOfType<winrt::NavigationView>(*this);
    UpdateHeaderAnimation(owner, true /* applyingTemplate */);
}

void NavigationViewItemBase::UpdateHeaderAnimation(const winrt::NavigationView& navigationView, bool applyingTemplate)
{
    if (!applyingTemplate && (!m_attachedHeaderAnimations || (!navigationView && !m_usesSharedHeaderAnimations)))
    {
        return;
    }

    auto const visual = winrt::ElementCompositionPreview::GetElementVisual(*this);
    if (!applyingTemplate && visual.ImplicitAnimations() != m_attachedHeaderAnimations)
    {
        // Moving an already-templated item must not replace animations supplied by the app.
        m_attachedHeaderAnimations = nullptr;
        return;
    }

    auto const compositor = visual.Compositor();
    auto const animations = navigationView ?
        winrt::get_self<NavigationView>(navigationView)->GetHeaderAnimations(compositor) :
        NavigationView::CreateHeaderAnimations(compositor);
    if (applyingTemplate || animations != m_attachedHeaderAnimations)
    {
        visual.ImplicitAnimations(animations);
        m_attachedHeaderAnimations = animations;
        m_usesSharedHeaderAnimations = static_cast<bool>(navigationView);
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
            // An item that already has this owner has propagated it to its children, so only new items are walked.
            auto const itemImpl = winrt::get_self<NavigationViewItemBase>(item);
            if (itemImpl->GetNavigationView() != navigationView)
            {
                itemImpl->SetNavigationViewParent(navigationView);
            }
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
