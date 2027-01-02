// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "NavigationViewItemBase.g.h"
#include "NavigationViewHelper.h"
#include "NavigationViewItemBase.properties.h"

class NavigationViewItemBase :
    public ReferenceTracker<NavigationViewItemBase, winrt::implementation::NavigationViewItemBaseT, winrt::composable>,
    public NavigationViewItemBaseProperties
{
public:

    NavigationViewItemBase();

    // Promote all overrides that our derived classes want into virtual so that our shim will call them.
    // IFrameworkElementOverrides
    virtual void OnApplyTemplate();
    void OnLoaded(winrt::IInspectable const&, winrt::RoutedEventArgs const&);

    // IUIElementOverrides
    virtual winrt::AutomationPeer OnCreateAutomationPeer()
    {
        return __super::OnCreateAutomationPeer();
    }

    // IContentControlOverrides
    virtual void OnContentChanged(winrt::IInspectable const& oldContent, winrt::IInspectable const& newContent)
    {
        __super::OnContentChanged(oldContent, newContent);
    }

    // IControlOverrides overrides
    virtual void OnGotFocus(winrt::RoutedEventArgs const& e)
    {
        __super::OnGotFocus(e);
    }

    virtual void OnLostFocus(winrt::RoutedEventArgs const& e)
    {
        __super::OnLostFocus(e);
    }

    void OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

    // {x:Bind} calls this setter for every item it binds, also when the value stays the same and no property change is raised.
    // {Binding} does not call it.
    using NavigationViewItemBaseProperties::IsSelected;
    void IsSelected(bool value)
    {
        m_isSelectedSetForCurrentItem = true;
        NavigationViewItemBaseProperties::IsSelected(value);
    }

    NavigationViewRepeaterPosition Position() const;
    void Position(NavigationViewRepeaterPosition value);
    virtual void OnNavigationViewItemBasePositionChanged() {}

    void Depth(int depth);
    int Depth() const;
    virtual void OnNavigationViewItemBaseDepthChanged() {}

    virtual void OnNavigationViewItemBaseIsSelectedChanged() {}

    winrt::NavigationView GetNavigationView() const;
    winrt::SplitView GetSplitView() const;
    void SetNavigationViewParent(winrt::NavigationView const& navigationView);
    virtual void OnNavigationViewItemBaseParentChanged() {}
    static void SetNavigationViewParentForItems(const winrt::IInspectable& items, const winrt::NavigationView& navigationView);
    static std::vector<winrt::IInspectable> GetMenuItems(const winrt::IInspectable& items);

    // TODO: Constant is a temporary measure. Potentially expose using TemplateSettings.
    static constexpr int c_itemIndentation = 31;

    void IsTopLevelItem(bool isTopLevelItem) { m_isTopLevelItem = isTopLevelItem; };
    bool IsTopLevelItem() const { return m_isTopLevelItem; };

    void CreatedByNavigationViewItemsFactory(bool createdByNavigationViewItemsFactory) { m_createdByNavigationViewItemsFactory = createdByNavigationViewItemsFactory; };
    bool CreatedByNavigationViewItemsFactory() { return m_createdByNavigationViewItemsFactory; };

    // The app supplied this container as a menu item, possibly one a template or NavigationViewItemsFactory made earlier.
    // It is removed from its template's recycle pool and must never be pooled again.
    void MarkAsAppItem();
    bool IsAppItem() const { return m_isAppItem; };

    void IsInNavigationViewOwnedRepeater(bool isInNavigationViewOwnedRepeater) { m_isInNavigationViewOwnedRepeater = isInNavigationViewOwnedRepeater; };
    bool IsInNavigationViewOwnedRepeater() const { return m_isInNavigationViewOwnedRepeater; };

    void IsSelectedSetForCurrentItem(bool isSelectedSetForCurrentItem) { m_isSelectedSetForCurrentItem = isSelectedSetForCurrentItem; };
    // Also true if IsSelected has a {Binding}.
    bool IsSelectedSetForCurrentItem() const;

protected:

    winrt::weak_ref<winrt::NavigationView> m_navigationView{ nullptr };

private:

    NavigationViewRepeaterPosition m_position{ NavigationViewRepeaterPosition::LeftNav };
    int m_depth{ 0 };
    bool m_isTopLevelItem{ false };

    // Flag to keep track of whether this item was created by the custom internal NavigationViewItemsFactory.
    // This is required in order to achieve proper recycling
    bool m_createdByNavigationViewItemsFactory{ false };
    bool m_isAppItem{ false };
    bool m_isInNavigationViewOwnedRepeater{ false };

    // Whether the IsSelected setter ran since NavigationViewItemsFactory handed out this container for its current item.
    // If not, IsSelected can be left over from the previous item.
    bool m_isSelectedSetForCurrentItem{ false };
};
