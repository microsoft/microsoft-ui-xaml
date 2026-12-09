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

    NavigationViewRepeaterPosition Position() const;
    void Position(NavigationViewRepeaterPosition value);
    virtual void OnNavigationViewItemBasePositionChanged() {}

    void Depth(int depth);
    int Depth() const;
    virtual void OnNavigationViewItemBaseDepthChanged() {}

    virtual void OnNavigationViewItemBaseIsSelectedChanged() {}

    winrt::NavigationView GetNavigationView() const;
    void UpdateHeaderAnimation(const winrt::NavigationView& navigationView, bool applyingTemplate = false);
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

    void IsInNavigationViewOwnedRepeater(bool isInNavigationViewOwnedRepeater) { m_isInNavigationViewOwnedRepeater = isInNavigationViewOwnedRepeater; };
    bool IsInNavigationViewOwnedRepeater() const { return m_isInNavigationViewOwnedRepeater; };

protected:

    void AttachHeaderAnimation();
    winrt::weak_ref<winrt::NavigationView> m_navigationView{ nullptr };

private:

    NavigationViewRepeaterPosition m_position{ NavigationViewRepeaterPosition::LeftNav };
    int m_depth{ 0 };
    bool m_isTopLevelItem{ false };

    // Flag to keep track of whether this item was created by the custom internal NavigationViewItemsFactory.
    // This is required in order to achieve proper recycling
    bool m_createdByNavigationViewItemsFactory{ false };
    bool m_isInNavigationViewOwnedRepeater{ false };
    bool m_usesSharedHeaderAnimations{ false };
    winrt::ImplicitAnimationCollection m_attachedHeaderAnimations{ nullptr };
};
