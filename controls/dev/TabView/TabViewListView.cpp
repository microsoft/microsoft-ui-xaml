// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ResourceAccessor.h"
#include "Utils.h"
#include "TabViewListView.h"
#include "TabViewItem.h"
#include "TabView.h"
#include "SharedHelpers.h"

#include "TabViewListView.properties.cpp"

TabViewListView::TabViewListView()
{
    SetDefaultStyleKey(this);

    ContainerContentChanging({ this, &TabViewListView::OnContainerContentChanging });

    RegisterPropertyChangedCallback(winrt::Selector::SelectedIndexProperty(), { this, &TabViewListView::OnSelectedIndexPropertyChanged });
}

void TabViewListView::OnSelectedIndexPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    UpdateBottomBorderVisualState();
}

// IItemsControlOverrides

winrt::DependencyObject TabViewListView::GetContainerForItemOverride()
{
    return winrt::make<TabViewItem>();
}

bool TabViewListView::IsItemItsOwnContainerOverride(winrt::IInspectable const& args)
{
    bool isItemItsOwnContainer = false;
    if (const auto item = args.try_as<winrt::TabViewItem>())
    {
        isItemItsOwnContainer = static_cast<bool>(item);
    }
    return isItemItsOwnContainer;
}

void TabViewListView::OnItemsChanged(winrt::IInspectable const& item)
{
    __super::OnItemsChanged(item);

    if (const auto tabView = SharedHelpers::GetAncestorOfType<winrt::TabView>(winrt::VisualTreeHelper::GetParent(*this)))
    {
        const auto internalTabView = winrt::get_self<TabView>(tabView);
        internalTabView->OnItemsChanged(item);
    }
    UpdateBottomBorderVisualState();
}

void TabViewListView::PrepareContainerForItemOverride(const winrt::DependencyObject& element, const winrt::IInspectable& item)
{
    const auto itemContainer = element.as<winrt::TabViewItem>();
    const auto tvi = winrt::get_self<TabViewItem>(itemContainer);

    // Always resolve the current TabView owner so tabs moved between live TabViews or
    // reinserted after owner property changes receive up-to-date modes and placement.
    if (const auto currentTabView = SharedHelpers::GetAncestorOfType<winrt::TabView>(winrt::VisualTreeHelper::GetParent(*this)))
    {
        auto currentTabViewImpl = winrt::get_self<TabView>(currentTabView);
        if (tvi->GetParentTabView() != currentTabView)
        {
            tvi->SetParentTabView(currentTabView);
        }

        tvi->OnTabViewWidthModeChanged(currentTabView.TabWidthMode());
        tvi->OnCloseButtonOverlayModeChanged(currentTabView.CloseButtonOverlayMode());
        tvi->OnTabStripPlacementChanged(currentTabViewImpl->GetTabStripPlacement());

        currentTabViewImpl->UpdateItemsPanelOrientation();
        currentTabViewImpl->UpdateTabWidths();
    }

    __super::PrepareContainerForItemOverride(element, item);
}

void TabViewListView::OnContainerContentChanging(const winrt::IInspectable& sender, const winrt::Microsoft::UI::Xaml::Controls::ContainerContentChangingEventArgs& args)
{
    if (const auto tabView = SharedHelpers::GetAncestorOfType<winrt::TabView>(winrt::VisualTreeHelper::GetParent(*this)))
    {
        const auto internalTabView = winrt::get_self<TabView>(tabView);
        internalTabView->UpdateTabContent();
    }
}

void TabViewListView::UpdateBottomBorderVisualState()
{
    bool isVertical = false;
    if (const auto tabView = SharedHelpers::GetAncestorOfType<winrt::TabView>(winrt::VisualTreeHelper::GetParent(*this)))
    {
        isVertical = winrt::get_self<TabView>(tabView)->IsVerticalTabStrip();
    }

    winrt::VisualStateManager::GoToState(
        *this,
        (!isVertical && SelectedIndex() == 0) ? L"LeftBottomBorderLineShort" : L"LeftBottomBorderLineNormal",
        false /*useTransitions*/);

    winrt::VisualStateManager::GoToState(
        *this,
        (!isVertical && SelectedIndex() == (int)(Items().Size() - 1)) ? L"RightBottomBorderLineShort" : L"RightBottomBorderLineNormal",
        false /*useTransitions*/);
}
