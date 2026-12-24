// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"

#include "NavigationView.h"
#include "Vector.h"
#include "BindableVector.h"
#include "NavigationViewDisplayModeChangedEventArgs.h"
#include "NavigationViewPaneClosingEventArgs.h"
#include "NavigationViewBackRequestedEventArgs.h"
#include "ResourceAccessor.h"
#include "CppWinRTHelpers.h"
#include "NavigationViewItem.h"
#include "NavigationViewSelectionChangedEventArgs.h"
#include "NavigationViewItemInvokedEventArgs.h"
#include "RuntimeProfiler.h"
#include "Utils.h"
#include "MuxcTraceLogging.h"
#include "NavigationViewItemBaseRevokers.h"
#include "IndexPath.h"
#include "InspectingDataSource.h"
#include "QPCTimer.h"
#include "BuildTreeScheduler.h"
#include "NavigationViewAutomationPeer.h"
#include "StackLayout.h"
#include "ItemsRepeater.h"
#include "SelectionNode.h"
#include "SelectionModel.h"
#include <ItemsRepeater.common.h>
#include "NavigationViewItemExpandingEventArgs.h"
#include "NavigationViewItemCollapsedEventArgs.h"
#include "InspectingDataSource.h"

// General items
static constexpr auto c_togglePaneButtonName = L"TogglePaneButton"sv;
static constexpr auto c_paneTitleHolderFrameworkElement = L"PaneTitleHolder"sv;
static constexpr auto c_paneTitleFrameworkElement = L"PaneTitleTextBlock"sv;
static constexpr auto c_rootSplitViewName = L"RootSplitView"sv;
static constexpr auto c_menuItemsHost = L"MenuItemsHost"sv;
static constexpr auto c_footerMenuItemsHost = L"FooterMenuItemsHost"sv;
static constexpr auto c_selectionIndicatorName = L"SelectionIndicator"sv;
static constexpr auto c_paneContentGridName = L"PaneContentGrid"sv;
static constexpr auto c_rootGridName = L"RootGrid"sv;
static constexpr auto c_contentGridName = L"ContentGrid"sv;
static constexpr auto c_searchButtonName = L"PaneAutoSuggestButton"sv;
static constexpr auto c_paneToggleButtonIconGridColumnName = L"PaneToggleButtonIconWidthColumn"sv;
static constexpr auto c_togglePaneTopPadding = L"TogglePaneTopPadding"sv;
static constexpr auto c_contentPaneTopPadding = L"ContentPaneTopPadding"sv;
static constexpr auto c_contentLeftPadding = L"ContentLeftPadding"sv;
static constexpr auto c_navViewBackButton = L"NavigationViewBackButton"sv;
static constexpr auto c_navViewBackButtonToolTip = L"NavigationViewBackButtonToolTip"sv;
static constexpr auto c_navViewCloseButton = L"NavigationViewCloseButton"sv;
static constexpr auto c_navViewCloseButtonToolTip = L"NavigationViewCloseButtonToolTip"sv;
static constexpr auto c_paneShadowReceiverCanvas = L"PaneShadowReceiver"sv;
static constexpr auto c_flyoutRootGrid = L"FlyoutRootGrid"sv;
static constexpr auto c_settingsItemTag = L"Settings"sv;

// DisplayMode Top specific items
static constexpr auto c_topNavMenuItemsHost = L"TopNavMenuItemsHost"sv;
static constexpr auto c_topNavFooterMenuItemsHost = L"TopFooterMenuItemsHost"sv;
static constexpr auto c_topNavOverflowButton = L"TopNavOverflowButton"sv;
static constexpr auto c_topNavMenuItemsOverflowHost = L"TopNavMenuItemsOverflowHost"sv;
static constexpr auto c_topNavGrid = L"TopNavGrid"sv;
static constexpr auto c_topNavContentOverlayAreaGrid = L"TopNavContentOverlayAreaGrid"sv;
static constexpr auto c_leftNavPaneAutoSuggestBoxPresenter = L"PaneAutoSuggestBoxPresenter"sv;
static constexpr auto c_topNavPaneAutoSuggestBoxPresenter = L"TopPaneAutoSuggestBoxPresenter"sv;
static constexpr auto c_paneTitlePresenter = L"PaneTitlePresenter"sv;

// DisplayMode Left specific items
static constexpr auto c_leftNavFooterContentBorder = L"FooterContentBorder"sv;
static constexpr auto c_leftNavPaneHeaderContentBorder = L"PaneHeaderContentBorder"sv;
static constexpr auto c_leftNavPaneCustomContentBorder = L"PaneCustomContentBorder"sv;

static constexpr auto c_itemsContainer = L"ItemsContainerGrid"sv;
static constexpr auto c_itemsContainerRow = L"ItemsContainerRow"sv;
static constexpr auto c_menuItemsScrollViewer = L"MenuItemsScrollViewer"sv;
static constexpr auto c_footerItemsScrollViewer = L"FooterItemsScrollViewer"sv;

static constexpr auto c_paneHeaderOnTopPane = L"PaneHeaderOnTopPane"sv;
static constexpr auto c_paneTitleOnTopPane = L"PaneTitleOnTopPane"sv;
static constexpr auto c_paneCustomContentOnTopPane = L"PaneCustomContentOnTopPane"sv;
static constexpr auto c_paneFooterOnTopPane = L"PaneFooterOnTopPane"sv;
static constexpr auto c_paneHeaderCloseButtonColumn = L"PaneHeaderCloseButtonColumn"sv;
static constexpr auto c_paneHeaderToggleButtonColumn = L"PaneHeaderToggleButtonColumn"sv;
static constexpr auto c_paneHeaderContentBorderRow = L"PaneHeaderContentBorderRow"sv;

static constexpr auto c_separatorVisibleStateName = L"SeparatorVisible";
static constexpr auto c_separatorCollapsedStateName = L"SeparatorCollapsed";

static constexpr int c_backButtonHeight = 40;
static constexpr int c_backButtonWidth = 40;
static constexpr int c_paneToggleButtonHeight = 40;
static constexpr int c_paneToggleButtonWidth = 40;
static constexpr int c_toggleButtonHeightWithNoBackButton = 56;
static constexpr int c_backButtonRowDefinition = 1;
static constexpr float c_paneElevationTranslationZ = 32;
static constexpr double c_paneOverlayShadowDepth = 16.0;

static constexpr int c_mainMenuBlockIndex = 0;
static constexpr int c_footerMenuBlockIndex = 1;

static constexpr auto c_shadowCaster = L"ShadowCaster"sv;
static constexpr auto c_shadowCasterEaseOutStoryboard = L"ShadowCasterEaseOutStoryboard"sv;
static constexpr auto c_paneOverlayShadowDepthName{ L"PaneOverlayShadowDepth"sv };

constexpr int s_itemNotFound{ -1 };

// Change to 'true' to turn on debugging outputs in Output window
bool NavigationViewTrace::s_IsDebugOutputEnabled{ false };
bool NavigationViewTrace::s_IsVerboseDebugOutputEnabled{ false };

NavigationView::~NavigationView()
{
    UnhookEventsAndClearFields(true);
}

// IUIElement / IUIElementOverridesHelper
winrt::AutomationPeer NavigationView::OnCreateAutomationPeer()
{
    return winrt::make<NavigationViewAutomationPeer>(*this);
}

void NavigationView::UnhookEventsAndClearFields(bool isFromDestructor)
{
    // Revoke per-item revokers early (before template fields are nulled) so we revoke against still-connected sources.
    if (isFromDestructor)
    {
        m_selectionChangedRevoker.revoke();
        m_autoSuggestBoxQuerySubmittedRevoker.revoke();
        ClearAllNavigationViewItemBaseRevokers();
    }

    m_titleBarMetricsChangedRevoker.revoke();
    m_titleBarIsVisibleChangedRevoker.revoke();
    m_paneToggleButtonClickRevoker.revoke();

    m_settingsItem.set(nullptr);

    m_paneSearchButtonClickRevoker.revoke();
    m_paneSearchButton.set(nullptr);

    m_paneHeaderOnTopPane.set(nullptr);
    m_paneTitleOnTopPane.set(nullptr);

    m_itemsContainerSizeChangedRevoker.revoke();
    m_rootSplitViewSizeChangedRevoker.revoke();
    m_rootSplitViewClip.set(nullptr);
    m_paneTitleHolderFrameworkElementSizeChangedRevoker.revoke();
    m_paneTitleHolderFrameworkElement.set(nullptr);

    m_paneTitleFrameworkElement.set(nullptr);
    m_paneTitlePresenter.set(nullptr);

    m_paneHeaderCloseButtonColumn.set(nullptr);
    m_paneHeaderToggleButtonColumn.set(nullptr);
    m_paneHeaderContentBorderRow.set(nullptr);

    m_leftNavItemsRepeaterElementPreparedRevoker.revoke();
    m_leftNavItemsRepeaterElementClearingRevoker.revoke();
    m_leftNavRepeaterLoadedRevoker.revoke();
    m_leftNavRepeaterGettingFocusRevoker.revoke();
    m_leftNavRepeater.set(nullptr);

    m_topNavItemsRepeaterElementPreparedRevoker.revoke();
    m_topNavItemsRepeaterElementClearingRevoker.revoke();
    m_topNavRepeaterLoadedRevoker.revoke();
    m_topNavRepeaterGettingFocusRevoker.revoke();
    m_topNavRepeater.set(nullptr);

    m_leftNavFooterMenuItemsRepeaterElementPreparedRevoker.revoke();
    m_leftNavFooterMenuItemsRepeaterElementClearingRevoker.revoke();
    m_leftNavFooterMenuRepeaterLoadedRevoker.revoke();
    m_leftNavFooterMenuRepeaterGettingFocusRevoker.revoke();
    m_leftNavFooterMenuRepeater.set(nullptr);

    m_topNavFooterMenuItemsRepeaterElementPreparedRevoker.revoke();
    m_topNavFooterMenuItemsRepeaterElementClearingRevoker.revoke();
    m_topNavFooterMenuRepeaterLoadedRevoker.revoke();
    m_topNavFooterMenuRepeaterGettingFocusRevoker.revoke();
    m_topNavFooterMenuRepeater.set(nullptr);

    m_footerItemsCollectionChangedRevoker.revoke();
    m_menuItemsCollectionChangedRevoker.revoke();

    m_topNavOverflowItemsRepeaterElementPreparedRevoker.revoke();
    m_topNavOverflowItemsRepeaterElementClearingRevoker.revoke();
    m_topNavRepeaterOverflowView.set(nullptr);

    m_topNavOverflowItemsCollectionChangedRevoker.revoke();

    m_shadowCasterEaseOutStoryboardRevoker.revoke();
}

NavigationView::NavigationView()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_NavigationView);
    SetValue(s_TemplateSettingsProperty, winrt::make<::NavigationViewTemplateSettings>());
    SetDefaultStyleKey(this);

    SizeChanged({ this, &NavigationView::OnSizeChanged });

    m_selectionModelSource = winrt::make<Vector<winrt::IInspectable>>(2);
    m_selectionModelSource.Append(nullptr);
    m_selectionModelSource.Append(nullptr);

    auto items = winrt::make<Vector<winrt::IInspectable>>();
    SetValue(s_MenuItemsProperty, items);

    auto footerItems = winrt::make<Vector<winrt::IInspectable>>();
    SetValue(s_FooterMenuItemsProperty, footerItems);

    // Previously we used get_weak() here, but we found the potential to hit a 
    // refcounting problem where in some scenarios the outer object gets
    // an extra Release() in this process.
    auto weakThis {winrt::make_weak(static_cast<winrt::NavigationView>(*this))};
    m_topDataProvider.OnRawDataChanged(
        [weakThis](const winrt::NotifyCollectionChangedEventArgs& args)
        {
            if(auto strongThis = weakThis.get())
            {
                NavigationView* rawThis = winrt::get_self<NavigationView>(strongThis);
                rawThis->OnTopNavDataSourceChanged(args);
            }
        });

    Unloaded({ this, &NavigationView::OnUnloaded });
    Loaded({ this, &NavigationView::OnLoaded });

    m_selectionModel.SingleSelect(true);
    m_selectionModel.Source(m_selectionModelSource);
    m_selectionChangedRevoker = m_selectionModel.SelectionChanged(winrt::auto_revoke, { this, &NavigationView::OnSelectionModelSelectionChanged });
    m_childrenRequestedRevoker = m_selectionModel.ChildrenRequested(winrt::auto_revoke, { this, &NavigationView::OnSelectionModelChildrenRequested });

    m_navigationViewItemsFactory = winrt::make_self<NavigationViewItemsFactory>();

    static const auto s_NavigationViewItemBaseRevokersPropertyInit = []()
    {
        s_NavigationViewItemBaseRevokersProperty =
            InitializeDependencyProperty(
                L"NavigationViewItemBaseRevokers",
                winrt::name_of<winrt::IInspectable>(),
                winrt::name_of<winrt::NavigationViewItemBase>(),
                true /* isAttached */,
                nullptr /* defaultValue */);
        return false;
    }();
}

void NavigationView::OnSelectionModelChildrenRequested(const winrt::SelectionModel& selectionModel, const winrt::SelectionModelChildrenRequestedEventArgs& e)
{
    // this is main menu or footer
    if (e.SourceIndex().GetSize() == 1)
    {
        e.Children(e.Source());
    }
    else if (auto nvi = e.Source().try_as<winrt::NavigationViewItem>())
    {
        e.Children(GetChildren(nvi));
    }
    else if (auto const children = GetChildrenForItemInIndexPath(e.SourceIndex(), true /*forceRealize*/))
    {
        e.Children(children);
    }
}

void NavigationView::OnFooterItemsSourceCollectionChanged(const winrt::IInspectable&, const winrt::IInspectable&)
{
    UpdateFooterRepeaterItemsSource(false /*sourceCollectionReset*/, true /*sourceCollectionChanged*/);

    // Pane footer items changed. This means we might need to reevaluate the pane layout.
    UpdatePaneLayout();
}

void NavigationView::OnOverflowItemsSourceCollectionChanged(const winrt::IInspectable&, const winrt::IInspectable&)
{
    if (m_topNavRepeaterOverflowView.get().ItemsSourceView().Count() == 0)
    {
        SetOverflowButtonVisibility(winrt::Visibility::Collapsed);
    }
    else
    {
        SetOverflowButtonVisibility(winrt::Visibility::Visible);
    }
}

void NavigationView::OnSelectionModelSelectionChanged(const winrt::SelectionModel& selectionModel, const winrt::SelectionModelSelectionChangedEventArgs& e)
{
    auto selectedItem = selectionModel.SelectedItem();

    // Ignore this callback if:
    // 1. the SelectedItem property of NavigationView is already set to the item
    //    being passed in this callback. This is because the item has already been selected
    //    via API and we are just updating the m_selectionModel state to accurately reflect the new selection.
    // 2. Template has not been applied yet. SelectionModel's selectedIndex state will get properly updated
    //    after the repeater finishes loading.
    // TODO: Update SelectedItem comparison to work for the exact same item datasource scenario
    if (m_shouldIgnoreNextSelectionChange || selectedItem == SelectedItem() || !m_appliedTemplate)
    {
        return;
    }

    bool setSelectedItem = true;
    auto const selectedIndex = selectionModel.SelectedIndex();

    if (IsTopNavigationView())
    {
        // If selectedIndex does not exist, means item is being deselected through API
        auto const isInOverflow = (selectedIndex && selectedIndex.GetSize() > 1)
            ? selectedIndex.GetAt(0) == c_mainMenuBlockIndex && !m_topDataProvider.IsItemInPrimaryList(selectedIndex.GetAt(1))
            : false;
        if (isInOverflow)
        {
            // We only want to close the overflow flyout and move the item on selection if it is a leaf node
            auto const itemShouldBeMoved = [selectedIndex, this]()
            {
                if (auto const selectedContainer = GetContainerForIndexPath(selectedIndex))
                {
                    if (auto const selectedNVI = selectedContainer.try_as<winrt::NavigationViewItem>())
                    {
                        if (DoesNavigationViewItemHaveChildren(selectedNVI))
                        {
                            return false;
                        }
                    }
                }
                return true;
            }();

            bool deferParentSelection = false;
            if (itemShouldBeMoved)
            {
                if (IsTopNavRepeaterLayoutInProgress())
                {
                    QueueDeferredOverflowPromotion(selectedItem);
                }
                else
                {
                    SelectandMoveOverflowItem(selectedItem, selectedIndex, true /*closeFlyout*/);
                    setSelectedItem = false;
                }
            }
            else
            {
                m_moveTopNavOverflowItemOnFlyoutClose = true;
                deferParentSelection = true;
            }

            if (setSelectedItem)
            {
                auto const prevDeferredParent = m_deferredOverflowParentSelectionItem;
                m_deferredOverflowParentSelectionItem = deferParentSelection ? selectedItem : nullptr;
                auto restoreDefer = gsl::finally([this, prevDeferredParent]()
                {
                    m_deferredOverflowParentSelectionItem = prevDeferredParent;
                });
                SetSelectedItemAndExpectItemInvokeWhenSelectionChangedIfNotInvokedFromAPI(selectedItem);
                setSelectedItem = false;
            }
        }
    }

    if (setSelectedItem)
    {
        SetSelectedItemAndExpectItemInvokeWhenSelectionChangedIfNotInvokedFromAPI(selectedItem);
    }
}

// Index paths are { menu block (main menu or footer), top-level index, child index, grandchild index, ... },
// so a top-level item's path has exactly two entries.
static bool IsTopLevelIndexPath(const winrt::IndexPath& ip)
{
    return ip.GetSize() == 2;
}

void NavigationView::SelectandMoveOverflowItem(winrt::IInspectable const& selectedItem, winrt::IndexPath const& selectedIndex, bool closeFlyout)
{
    // A move is happening now, so clear any earlier deferred overflow-parent move from the same flyout session.
    m_moveTopNavOverflowItemOnFlyoutClose = false;

    // SelectOverflowItem is moving data in/out of overflow.
    auto scopeGuard = gsl::finally([this]()
        {
            m_selectionChangeFromOverflowMenu = false;
        });
    m_selectionChangeFromOverflowMenu = true;

    if (closeFlyout)
    {
        CloseTopNavigationViewFlyout();

        // The flyout's Closing handler can modify the items source or the selection.
        const auto currentIndex = m_selectionModel.SelectedIndex();
        if (!currentIndex || currentIndex.CompareTo(selectedIndex) != 0)
        {
            return;
        }
        // An equal index path can now refer to a different item, e.g. when the item was removed and its successor selected.
        // Only a top-level item can be checked against the top-level data provider.
        if (IsTopLevelIndexPath(selectedIndex) && m_topDataProvider.IndexOf(selectedItem) != selectedIndex.GetAt(1))
        {
            return;
        }
    }

    SelectOverflowItem(selectedItem, selectedIndex);
}

// We only need to close the flyout if the selected item is a leaf node
void NavigationView::CloseFlyoutIfRequired(const winrt::NavigationViewItem& selectedItem)
{
    auto const selectedIndex = m_selectionModel.SelectedIndex();
    const bool isInModeWithFlyout = [this]()
    {
        if (auto splitView = m_rootSplitView.get())
        {
            // Check if the pane is closed and if the splitview is in either compact mode.
            const auto splitViewDisplayMode = splitView.DisplayMode();
            return (!splitView.IsPaneOpen() && (splitViewDisplayMode == winrt::SplitViewDisplayMode::CompactOverlay || splitViewDisplayMode == winrt::SplitViewDisplayMode::CompactInline)) ||
                    PaneDisplayMode() == winrt::NavigationViewPaneDisplayMode::Top;
        }
        return false;
    }();

    if (isInModeWithFlyout && selectedIndex && !DoesNavigationViewItemHaveChildren(selectedItem))
    {
        // Item selected is a leaf node, find top level parent and close flyout
        if (auto const rootItem = GetContainerForIndex(selectedIndex.GetAt(1), selectedIndex.GetAt(0) == c_footerMenuBlockIndex /* inFooter */))
        {
            if (auto const nvi = rootItem.try_as<winrt::NavigationViewItem>())
            {
                auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
                if (nviImpl->ShouldRepeaterShowInFlyout())
                {
                    nvi.IsExpanded(false);
                }
            }
        }
    }
}

void NavigationView::OnApplyTemplate()
{
    // Stop update anything because of PropertyChange during OnApplyTemplate. Update them all together at the end of this function
    m_appliedTemplate = false;
    auto scopeGuard = gsl::finally([this]()
        {
            m_fromOnApplyTemplate = false;
        });
    m_fromOnApplyTemplate = true;

    UnhookEventsAndClearFields();

    winrt::IControlProtected controlProtected = *this;

    // Set up the pane toggle button click handler
    if (auto paneToggleButton = GetTemplateChildT<winrt::Button>(c_togglePaneButtonName, controlProtected))
    {
        m_paneToggleButton.set(paneToggleButton);
        m_paneToggleButtonClickRevoker = paneToggleButton.Click(winrt::auto_revoke, { this, &NavigationView::OnPaneToggleButtonClick });

        SetPaneToggleButtonAutomationName();

        winrt::KeyboardAccelerator keyboardAccelerator;
        keyboardAccelerator.Key(winrt::VirtualKey::Back);
        keyboardAccelerator.Modifiers(winrt::VirtualKeyModifiers::Windows);
        paneToggleButton.KeyboardAccelerators().Append(keyboardAccelerator);
    }

    m_leftNavPaneHeaderContentBorder.set(GetTemplateChildT<winrt::ContentControl>(c_leftNavPaneHeaderContentBorder, controlProtected));
    m_leftNavPaneCustomContentBorder.set(GetTemplateChildT<winrt::ContentControl>(c_leftNavPaneCustomContentBorder, controlProtected));
    m_leftNavFooterContentBorder.set(GetTemplateChildT<winrt::ContentControl>(c_leftNavFooterContentBorder, controlProtected));
    m_paneHeaderOnTopPane.set(GetTemplateChildT<winrt::ContentControl>(c_paneHeaderOnTopPane, controlProtected));
    m_paneTitleOnTopPane.set(GetTemplateChildT<winrt::ContentControl>(c_paneTitleOnTopPane, controlProtected));
    m_paneCustomContentOnTopPane.set(GetTemplateChildT<winrt::ContentControl>(c_paneCustomContentOnTopPane, controlProtected));
    m_paneFooterOnTopPane.set(GetTemplateChildT<winrt::ContentControl>(c_paneFooterOnTopPane, controlProtected));

    // Get a pointer to the root SplitView
    if (auto splitView = GetTemplateChildT<winrt::SplitView>(c_rootSplitViewName, controlProtected))
    {
        m_rootSplitView.set(splitView);
        m_splitViewIsPaneOpenChangedRevoker = RegisterPropertyChanged(splitView,
            winrt::SplitView::IsPaneOpenProperty(),
            { this, &NavigationView::OnSplitViewClosedCompactChanged });

        m_splitViewDisplayModeChangedRevoker = RegisterPropertyChanged(splitView,
            winrt::SplitView::DisplayModeProperty(),
            { this, &NavigationView::OnSplitViewClosedCompactChanged });

        m_splitViewPaneClosedRevoker = splitView.PaneClosed(winrt::auto_revoke, { this, &NavigationView::OnSplitViewPaneClosed });
        m_splitViewPaneClosingRevoker = splitView.PaneClosing(winrt::auto_revoke, { this, &NavigationView::OnSplitViewPaneClosing });
        m_splitViewPaneOpenedRevoker = splitView.PaneOpened(winrt::auto_revoke, { this, &NavigationView::OnSplitViewPaneOpened });
        m_splitViewPaneOpeningRevoker = splitView.PaneOpening(winrt::auto_revoke, { this, &NavigationView::OnSplitViewPaneOpening });
        m_rootSplitViewSizeChangedRevoker = splitView.SizeChanged(winrt::auto_revoke, { this, &NavigationView::OnRootSplitViewSizeChanged });

        UpdateIsClosedCompact();
    }

    m_topNavGrid.set(GetTemplateChildT<winrt::Grid>(c_topNavGrid, controlProtected));

    // Change code to NOT do this if we're in top nav mode, to prevent it from being realized:
    if (auto leftNavRepeater = GetTemplateChildT<winrt::ItemsRepeater>(c_menuItemsHost, controlProtected))
    {
        m_leftNavRepeater.set(leftNavRepeater);

        // API is currently in preview, so setting this via code.
        // Disabling virtualization for now because of https://github.com/microsoft/microsoft-ui-xaml/issues/2095
        if (auto stackLayout = leftNavRepeater.Layout().try_as<winrt::StackLayout>())
        {
            auto stackLayoutImpl = winrt::get_self<StackLayout>(stackLayout);
            stackLayoutImpl->IsVirtualizationEnabled(false);
        }

        m_leftNavItemsRepeaterElementPreparedRevoker = leftNavRepeater.ElementPrepared(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementPrepared });
        m_leftNavItemsRepeaterElementClearingRevoker = leftNavRepeater.ElementClearing(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementClearing });

        m_leftNavRepeaterLoadedRevoker = leftNavRepeater.Loaded(winrt::auto_revoke, { this, &NavigationView::OnRepeaterLoaded });

        m_leftNavRepeaterGettingFocusRevoker = leftNavRepeater.GettingFocus(winrt::auto_revoke, { this, &NavigationView::OnRepeaterGettingFocus });

        leftNavRepeater.ItemTemplate(*m_navigationViewItemsFactory);
    }

    // Change code to NOT do this if we're in left nav mode, to prevent it from being realized:
    if (auto topNavRepeater = GetTemplateChildT<winrt::ItemsRepeater>(c_topNavMenuItemsHost, controlProtected))
    {
        m_topNavRepeater.set(topNavRepeater);

        // API is currently in preview, so setting this via code
        if (auto stackLayout = topNavRepeater.Layout().try_as<winrt::StackLayout>())
        {
            auto stackLayoutImpl = winrt::get_self<StackLayout>(stackLayout);
            stackLayoutImpl->IsVirtualizationEnabled(false);
        }

        m_topNavItemsRepeaterElementPreparedRevoker = topNavRepeater.ElementPrepared(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementPrepared });
        m_topNavItemsRepeaterElementClearingRevoker = topNavRepeater.ElementClearing(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementClearing });

        m_topNavRepeaterLoadedRevoker = topNavRepeater.Loaded(winrt::auto_revoke, { this, &NavigationView::OnRepeaterLoaded });

        m_topNavRepeaterGettingFocusRevoker = topNavRepeater.GettingFocus(winrt::auto_revoke, { this, &NavigationView::OnRepeaterGettingFocus });

        topNavRepeater.ItemTemplate(*m_navigationViewItemsFactory);
    }

    // Change code to NOT do this if we're in left nav mode, to prevent it from being realized:
    if (auto topNavListOverflowRepeater = GetTemplateChildT<winrt::ItemsRepeater>(c_topNavMenuItemsOverflowHost, controlProtected))
    {
        m_topNavRepeaterOverflowView.set(topNavListOverflowRepeater);

        // API is currently in preview, so setting this via code.
        // Disabling virtualization for now because of https://github.com/microsoft/microsoft-ui-xaml/issues/2095
        if (auto stackLayout = topNavListOverflowRepeater.Layout().try_as<winrt::StackLayout>())
        {
            auto stackLayoutImpl = winrt::get_self<StackLayout>(stackLayout);
            stackLayoutImpl->IsVirtualizationEnabled(false);
        }

        m_topNavOverflowItemsRepeaterElementPreparedRevoker = topNavListOverflowRepeater.ElementPrepared(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementPrepared });
        m_topNavOverflowItemsRepeaterElementClearingRevoker = topNavListOverflowRepeater.ElementClearing(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementClearing });

        topNavListOverflowRepeater.ItemTemplate(*m_navigationViewItemsFactory);
    }

    if (auto topNavOverflowButton = GetTemplateChildT<winrt::Button>(c_topNavOverflowButton, controlProtected))
    {
        m_topNavOverflowButton.set(topNavOverflowButton);
        winrt::AutomationProperties::SetName(topNavOverflowButton, ResourceAccessor::GetLocalizedStringResource(SR_NavigationOverflowButtonName));
        topNavOverflowButton.Content(box_value(ResourceAccessor::GetLocalizedStringResource(SR_NavigationOverflowButtonText)));
        auto visual = winrt::ElementCompositionPreview::GetElementVisual(topNavOverflowButton);
        CreateAndAttachHeaderAnimation(visual);

        auto const toolTip = winrt::ToolTipService::GetToolTip(topNavOverflowButton);
        if (!toolTip)
        {
            auto const tooltip = winrt::ToolTip();
            tooltip.Content(box_value(ResourceAccessor::GetLocalizedStringResource(SR_NavigationOverflowButtonToolTip)));
            winrt::ToolTipService::SetToolTip(topNavOverflowButton, tooltip);
        }

        if (auto const flyoutBase = topNavOverflowButton.Flyout())
        {
            flyoutBase.ShouldConstrainToRootBounds(false);
            m_flyoutClosingRevoker = flyoutBase.Closing(winrt::auto_revoke, { this, &NavigationView::OnFlyoutClosing });
        }
    }

    // Change code to NOT do this if we're in top nav mode, to prevent it from being realized:
    if (auto leftFooterMenuNavRepeater = GetTemplateChildT<winrt::ItemsRepeater>(c_footerMenuItemsHost, controlProtected))
    {
        m_leftNavFooterMenuRepeater.set(leftFooterMenuNavRepeater);

        // API is currently in preview, so setting this via code.
        // Disabling virtualization for now because of https://github.com/microsoft/microsoft-ui-xaml/issues/2095
        if (auto stackLayout = leftFooterMenuNavRepeater.Layout().try_as<winrt::StackLayout>())
        {
            auto stackLayoutImpl = winrt::get_self<StackLayout>(stackLayout);
            stackLayoutImpl->IsVirtualizationEnabled(false);
        }

        m_leftNavFooterMenuItemsRepeaterElementPreparedRevoker = leftFooterMenuNavRepeater.ElementPrepared(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementPrepared });
        m_leftNavFooterMenuItemsRepeaterElementClearingRevoker = leftFooterMenuNavRepeater.ElementClearing(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementClearing });

        m_leftNavFooterMenuRepeaterLoadedRevoker = leftFooterMenuNavRepeater.Loaded(winrt::auto_revoke, { this, &NavigationView::OnRepeaterLoaded });

        m_leftNavFooterMenuRepeaterGettingFocusRevoker = leftFooterMenuNavRepeater.GettingFocus(winrt::auto_revoke, { this, &NavigationView::OnRepeaterGettingFocus });

        leftFooterMenuNavRepeater.ItemTemplate(*m_navigationViewItemsFactory);
    }

    // Change code to NOT do this if we're in left nav mode, to prevent it from being realized:
    if (auto topFooterMenuNavRepeater = GetTemplateChildT<winrt::ItemsRepeater>(c_topNavFooterMenuItemsHost, controlProtected))
    {
        m_topNavFooterMenuRepeater.set(topFooterMenuNavRepeater);

        // API is currently in preview, so setting this via code.
        // Disabling virtualization for now because of https://github.com/microsoft/microsoft-ui-xaml/issues/2095
        if (auto stackLayout = topFooterMenuNavRepeater.Layout().try_as<winrt::StackLayout>())
        {
            auto stackLayoutImpl = winrt::get_self<StackLayout>(stackLayout);
            stackLayoutImpl->IsVirtualizationEnabled(false);
        }

        m_topNavFooterMenuItemsRepeaterElementPreparedRevoker = topFooterMenuNavRepeater.ElementPrepared(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementPrepared });
        m_topNavFooterMenuItemsRepeaterElementClearingRevoker = topFooterMenuNavRepeater.ElementClearing(winrt::auto_revoke, { this, &NavigationView::OnRepeaterElementClearing });

        m_topNavFooterMenuRepeaterLoadedRevoker = topFooterMenuNavRepeater.Loaded(winrt::auto_revoke, { this, &NavigationView::OnRepeaterLoaded });

        m_topNavFooterMenuRepeaterGettingFocusRevoker = topFooterMenuNavRepeater.GettingFocus(winrt::auto_revoke, { this, &NavigationView::OnRepeaterGettingFocus });

        topFooterMenuNavRepeater.ItemTemplate(*m_navigationViewItemsFactory);
    }

    m_topNavContentOverlayAreaGrid.set(GetTemplateChildT<winrt::Border>(c_topNavContentOverlayAreaGrid, controlProtected));
    m_leftNavPaneAutoSuggestBoxPresenter.set(GetTemplateChildT<winrt::ContentControl>(c_leftNavPaneAutoSuggestBoxPresenter, controlProtected));
    m_topNavPaneAutoSuggestBoxPresenter.set(GetTemplateChildT<winrt::ContentControl>(c_topNavPaneAutoSuggestBoxPresenter, controlProtected));

    // Get pointer to the pane content area, for use in the selection indicator animation
    m_paneContentGrid.set(GetTemplateChildT<winrt::UIElement>(c_paneContentGridName, controlProtected));

    m_contentLeftPadding.set(GetTemplateChildT<winrt::FrameworkElement>(c_contentLeftPadding, controlProtected));

    m_paneHeaderCloseButtonColumn.set(GetTemplateChildT<winrt::ColumnDefinition>(c_paneHeaderCloseButtonColumn, controlProtected));
    m_paneHeaderToggleButtonColumn.set(GetTemplateChildT<winrt::ColumnDefinition>(c_paneHeaderToggleButtonColumn, controlProtected));
    m_paneHeaderContentBorderRow.set(GetTemplateChildT<winrt::RowDefinition>(c_paneHeaderContentBorderRow, controlProtected));
    m_paneTitleFrameworkElement.set(GetTemplateChildT<winrt::FrameworkElement>(c_paneTitleFrameworkElement, controlProtected));
    m_paneTitlePresenter.set(GetTemplateChildT<winrt::ContentControl>(c_paneTitlePresenter, controlProtected));

    if (auto paneTitleHolderFrameworkElement = GetTemplateChildT<winrt::FrameworkElement>(c_paneTitleHolderFrameworkElement, controlProtected))
    {
        m_paneTitleHolderFrameworkElement.set(paneTitleHolderFrameworkElement);
        m_paneTitleHolderFrameworkElementSizeChangedRevoker = paneTitleHolderFrameworkElement.SizeChanged(winrt::auto_revoke, { this, &NavigationView::OnPaneTitleHolderSizeChanged });
    }

    // Set automation name on search button
    if (auto button = GetTemplateChildT<winrt::Button>(c_searchButtonName, controlProtected))
    {
        m_paneSearchButton.set(button);
        m_paneSearchButtonClickRevoker = button.Click(winrt::auto_revoke, { this, &NavigationView::OnPaneSearchButtonClick });

        auto searchButtonName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationViewSearchButtonName);
        winrt::AutomationProperties::SetName(button, searchButtonName);
        auto toolTip = winrt::ToolTip();
        toolTip.Content(box_value(searchButtonName));
        winrt::ToolTipService::SetToolTip(button, toolTip);
    }

    if (auto backButton = GetTemplateChildT<winrt::Button>(c_navViewBackButton, controlProtected))
    {
        m_backButton.set(backButton);
        m_backButtonClickedRevoker = backButton.Click(winrt::auto_revoke, { this, &NavigationView::OnBackButtonClicked });

        winrt::hstring navigationName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationBackButtonName);
        winrt::AutomationProperties::SetName(backButton, navigationName);
    }

    // Register for changes in title bar layout
    if (auto currentView = SharedHelpers::TryGetCurrentCoreApplicationView())
    {
        if (auto coreTitleBar = currentView.TitleBar())
        {
            m_coreTitleBar.set(coreTitleBar);
            m_titleBarMetricsChangedRevoker = coreTitleBar.LayoutMetricsChanged(winrt::auto_revoke, { this, &NavigationView::OnTitleBarMetricsChanged });
            m_titleBarIsVisibleChangedRevoker = coreTitleBar.IsVisibleChanged(winrt::auto_revoke, { this, &NavigationView::OnTitleBarIsVisibleChanged });

            if (!m_topNavGrid)
            {
                m_togglePaneTopPadding.set(GetTemplateChildT<winrt::FrameworkElement>(c_togglePaneTopPadding, controlProtected));
                m_contentPaneTopPadding.set(GetTemplateChildT<winrt::FrameworkElement>(c_contentPaneTopPadding, controlProtected));
            }
        }
    }

    if (auto backButtonToolTip = GetTemplateChildT<winrt::ToolTip>(c_navViewBackButtonToolTip, controlProtected))
    {
        winrt::hstring navigationBackButtonToolTip = ResourceAccessor::GetLocalizedStringResource(SR_NavigationBackButtonToolTip);
        backButtonToolTip.Content(box_value(navigationBackButtonToolTip));
    }

    if (auto closeButton = GetTemplateChildT<winrt::Button>(c_navViewCloseButton, controlProtected))
    {
        m_closeButton.set(closeButton);
        m_closeButtonClickedRevoker = closeButton.Click(winrt::auto_revoke, { this, &NavigationView::OnPaneToggleButtonClick });

        winrt::hstring navigationName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationCloseButtonName);
        winrt::AutomationProperties::SetName(closeButton, navigationName);
    }

    if (auto closeButtonToolTip = GetTemplateChildT<winrt::ToolTip>(c_navViewCloseButtonToolTip, controlProtected))
    {
        winrt::hstring navigationCloseButtonToolTip = ResourceAccessor::GetLocalizedStringResource(SR_NavigationButtonOpenName);
        closeButtonToolTip.Content(box_value(navigationCloseButtonToolTip));
    }

    m_itemsContainerRow.set(GetTemplateChildT<winrt::RowDefinition>(c_itemsContainerRow, controlProtected));
    m_menuItemsScrollViewer.set(GetTemplateChildT<winrt::FrameworkElement>(c_menuItemsScrollViewer, controlProtected));
    m_footerItemsScrollViewer.set(GetTemplateChildT<winrt::FrameworkElement>(c_footerItemsScrollViewer, controlProtected));


    m_itemsContainerSizeChangedRevoker.revoke();
    if (const auto itemsContainer = GetTemplateChildT<winrt::FrameworkElement>(c_itemsContainer, controlProtected))
    {
        m_itemsContainer.set(itemsContainer);
        m_itemsContainerSizeChangedRevoker = itemsContainer.SizeChanged(winrt::auto_revoke, { this,&NavigationView::OnItemsContainerSizeChanged });
    }

    // Get hold of the outermost grid and enable XYKeyboardNavigationMode
    // However, we only want this to work in the content pane + the hamburger button (which is not inside the splitview)
    // so disable it on the grid in the content area of the SplitView
    if (auto rootGrid = GetTemplateChildT<winrt::Grid>(c_rootGridName, controlProtected))
    {
        rootGrid.XYFocusKeyboardNavigation(winrt::XYFocusKeyboardNavigationMode::Enabled);
    }

    if (auto contentGrid = GetTemplateChildT<winrt::Grid>(c_contentGridName, controlProtected))
    {
        contentGrid.XYFocusKeyboardNavigation(winrt::XYFocusKeyboardNavigationMode::Disabled);
    }

    m_accessKeyInvokedRevoker = AccessKeyInvoked(winrt::auto_revoke, { this, &NavigationView::OnAccessKeyInvoked });

    m_shadowCaster.set(GetTemplateChildT<winrt::Grid>(c_shadowCaster, controlProtected));
    m_shadowCasterEaseOutStoryboard.set(GetTemplateChildT<winrt::Storyboard>(c_shadowCasterEaseOutStoryboard, controlProtected));

    m_appliedTemplate = true;
    m_templateAppliedOnce = true;

    // Do initial setup
    UpdatePaneDisplayMode();
    UpdateHeaderVisibility();
    UpdatePaneTitleFrameworkElementParents();
    UpdateTitleBarPadding();
    UpdatePaneTabFocusNavigation();
    UpdateBackAndCloseButtonsVisibility();
    UpdateSingleSelectionFollowsFocusTemplateSetting();
    UpdatePaneVisibility();
    UpdateVisualState();
    UpdatePaneTitleMargins();
    UpdatePaneLayout();
    UpdatePaneOverlayGroup();
}

void NavigationView::UpdateRepeaterItemsSource(bool forceSelectionModelUpdate)
{
    auto const itemsSource = [this]()
    {
        if (auto const menuItemsSource = MenuItemsSource())
        {
            return menuItemsSource;
        }
        return MenuItems().as<winrt::IInspectable>();
    }();

    // Selection Model has same representation of data regardless
    // of pane mode, so only update if the ItemsSource data itself
    // has changed.
    if (forceSelectionModelUpdate)
    {
        m_selectionModelSource.SetAt(0, itemsSource);
    }

    m_menuItemsCollectionChangedRevoker.revoke();
    m_menuItemsSource = winrt::ItemsSourceView(itemsSource);
    m_menuItemsCollectionChangedRevoker = m_menuItemsSource.CollectionChanged(winrt::auto_revoke, { this, &NavigationView::OnMenuItemsSourceCollectionChanged });

    if (IsTopNavigationView())
    {
        UpdateLeftRepeaterItemSource(nullptr);
        UpdateTopNavRepeatersItemSource(itemsSource);
        InvalidateTopNavPrimaryLayout();
    }
    else
    {
        UpdateTopNavRepeatersItemSource(nullptr);
        UpdateLeftRepeaterItemSource(m_menuItemsSource);
    }

    if (!MenuItemsSource())
    {
        UpdateSelectionForMenuItems();
    }

    // Owners select preselected descendants, and root items in both menus take precedence over them.
    if (m_footerItemsSource)
    {
        NavigationViewItemBase::SetNavigationViewParentForItems(m_menuItemsSource, *this);
    }
}

void NavigationView::UpdateLeftRepeaterItemSource(const winrt::IInspectable& items)
{
    UpdateItemsRepeaterItemsSource(m_leftNavRepeater.get(), items);
    // Left pane repeater has a new items source, update pane layout.
    UpdatePaneLayout();
}

void NavigationView::UpdateTopNavRepeatersItemSource(const winrt::IInspectable& items)
{
    ++m_topDataProviderChangeGeneration;

    // Change data source and setup vectors
    m_topDataProvider.SetDataSource(items);

    // rebinding
    UpdateTopNavPrimaryRepeaterItemsSource(items);
    UpdateTopNavOverflowRepeaterItemsSource(items);
}

void NavigationView::UpdateTopNavPrimaryRepeaterItemsSource(const winrt::IInspectable& items)
{
    if (items)
    {
        UpdateItemsRepeaterItemsSource(m_topNavRepeater.get(), m_topDataProvider.GetPrimaryItems());
    }
    else
    {
        UpdateItemsRepeaterItemsSource(m_topNavRepeater.get(), nullptr);
    }
}

void NavigationView::UpdateTopNavOverflowRepeaterItemsSource(const winrt::IInspectable& items)
{
    m_topNavOverflowItemsCollectionChangedRevoker.revoke();

    if (const auto overflowRepeater = m_topNavRepeaterOverflowView.get())
    {
        if (items)
        {
            const auto itemsSource = m_topDataProvider.GetOverflowItems();
            overflowRepeater.ItemsSource(itemsSource);

            // We listen to changes to the overflow menu item collection so we can set the visibility of the overflow button
            // to collapsed when it no longer has any items.
            //
            // Normally, MeasureOverride() kicks off updating the button's visibility, however, it is not run when the overflow menu
            // only contains a *single* item and we
            // - either remove that menu item or
            // - remove menu items displayed in the NavigationView pane until there is enough room for the single overflow menu item
            //   to be displayed in the pane
            m_topNavOverflowItemsCollectionChangedRevoker = overflowRepeater.ItemsSourceView().CollectionChanged(winrt::auto_revoke, { this, &NavigationView::OnOverflowItemsSourceCollectionChanged });
        }
        else
        {
            overflowRepeater.ItemsSource(nullptr);
        }
    }
}

void NavigationView::UpdateItemsRepeaterItemsSource(const winrt::ItemsRepeater& ir,
    const winrt::IInspectable& itemsSource)
{
    if (ir)
    {
        ir.ItemsSource(itemsSource);
    }
}

void NavigationView::UpdateFooterRepeaterItemsSource(bool sourceCollectionReset, bool sourceCollectionChanged)
{
    if (!m_appliedTemplate) return;

    auto const itemsSource = [this]()
    {
        if (auto const menuItemsSource = FooterMenuItemsSource())
        {
            return menuItemsSource;
        }
        return FooterMenuItems().as<winrt::IInspectable>();
    }();


    UpdateItemsRepeaterItemsSource(m_leftNavFooterMenuRepeater.get(), nullptr);
    UpdateItemsRepeaterItemsSource(m_topNavFooterMenuRepeater.get(), nullptr);

    if (!m_settingsItem || sourceCollectionChanged || sourceCollectionReset)
    {
        auto dataSource = winrt::make<Vector<winrt::IInspectable>>();

        if (!m_settingsItem)
        {
            m_settingsItem.set(winrt::make < ::NavigationViewItem>());
            auto settingsItem = m_settingsItem.get();
            settingsItem.Name(L"SettingsItem");
            m_navigationViewItemsFactory.get()->SettingsItem(settingsItem);
        }

        if (sourceCollectionReset)
        {
            m_footerItemsCollectionChangedRevoker.revoke();
            m_footerItemsSource = nullptr;
        }

        const bool footerItemsSourceCreated = !m_footerItemsSource;
        if (!m_footerItemsSource)
        {
            m_footerItemsSource = winrt::ItemsSourceView(itemsSource);
            m_footerItemsCollectionChangedRevoker = m_footerItemsSource.CollectionChanged(winrt::auto_revoke, { this, &NavigationView::OnFooterItemsSourceCollectionChanged });
        }

        if (m_footerItemsSource)
        {
            auto settingsItem = m_settingsItem.get();
            const auto size = m_footerItemsSource.Count();

            for (int32_t i = 0; i < size; i++)
            {
                auto item = m_footerItemsSource.GetAt(i).as<winrt::IInspectable>();
                dataSource.Append(item);
            }

            if (IsSettingsVisible())
            {
                CreateAndHookEventsToSettings();
                // add settings item to the end of footer
                dataSource.Append(settingsItem);
            }
        }

        m_selectionModelSource.SetAt(1, dataSource);
        if (!FooterMenuItemsSource())
        {
            UpdateSelectionForMenuItems();
        }
        if (footerItemsSourceCreated && m_menuItemsSource)
        {
            NavigationViewItemBase::SetNavigationViewParentForItems(m_menuItemsSource, *this);
        }
        NavigationViewItemBase::SetNavigationViewParentForItems(m_footerItemsSource, *this);
    }

    if (IsTopNavigationView())
    {
        UpdateItemsRepeaterItemsSource(m_topNavFooterMenuRepeater.get(), m_selectionModelSource.GetAt(1));
    }
    else
    {
        if (const auto repeater = m_leftNavFooterMenuRepeater.get())
        {
            UpdateItemsRepeaterItemsSource(m_leftNavFooterMenuRepeater.get(), m_selectionModelSource.GetAt(1));

            // Footer items changed and we need to recalculate the layout.
            // However repeater "lags" behind, so we need to force it to reevaluate itself now.
            repeater.InvalidateMeasure();
            repeater.UpdateLayout();

            // Footer items changed, so let's update the pane layout.
            UpdatePaneLayout();
        }

        if (const auto settings = m_settingsItem.get())
        {
            settings.StartBringIntoView();
        }
    }
}

void NavigationView::OnFlyoutClosing(const winrt::IInspectable& sender, const winrt::FlyoutBaseClosingEventArgs& args)
{
    // If the user selected an parent item in the overflow flyout then the item has not been moved to top primary yet.
    // So we need to move it.
    if (m_moveTopNavOverflowItemOnFlyoutClose && !m_selectionChangeFromOverflowMenu)
    {
        m_moveTopNavOverflowItemOnFlyoutClose = false;

        auto const selectedIndex = m_selectionModel.SelectedIndex();
        if (selectedIndex && selectedIndex.GetSize() > 0)
        {
            if (auto const firstContainer = GetContainerForIndex(selectedIndex.GetAt(1), false /*infooter*/))
            {
                if (auto const firstNVI = firstContainer.try_as<winrt::NavigationViewItem>())
                {
                    // We want to collapse the top level item before we move it
                    firstNVI.IsExpanded(false);
                }
            }

            SelectandMoveOverflowItem(SelectedItem(), selectedIndex, false /*closeFlyout*/);
        }
    }
}

void NavigationView::OnNavigationViewItemBaseVisibilityPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    UpdatePaneLayout();
}

void NavigationView::OnNavigationViewItemIsSelectedPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    if (!m_appliedTemplate || (m_recyclingOverflowContainer && sender == m_recyclingOverflowContainer.get()))
    {
        return;
    }

    if (auto const nvi = sender.try_as<winrt::NavigationViewItem>())
    {
        // Check whether the container that triggered this call back is the selected container
        const bool isContainerSelectedInModel = IsContainerTheSelectedItemInTheSelectionModel(nvi);
        const bool isSelectedInContainer = nvi.IsSelected();

        if (isSelectedInContainer && !isContainerSelectedInModel)
        {
            auto indexPath = GetIndexPathForContainer(nvi);
            if (indexPath.GetSize() > 1)
            {
                UpdateSelectionModelSelection(indexPath);
            }
        }
        else if (!isSelectedInContainer && isContainerSelectedInModel)
        {
            auto indexPath = GetIndexPathForContainer(nvi);
            auto indexPathFromModel = m_selectionModel.SelectedIndex();

            if (indexPathFromModel)
            {
                if (indexPath.CompareTo(indexPathFromModel) ==  0)
                {
                    // Clear the parent chain too: the next selection's SelectAt can no longer see this item as the previous one.
                    // IsChildSelected callbacks can start a new selection, which then owns the selection model.
                    const auto generation = m_selectionChangeGeneration;
                    UpdateIsChildSelected(indexPath, nullptr);
                    if (generation == m_selectionChangeGeneration)
                    {
                        m_selectionModel.DeselectAt(indexPath);
                    }
                }
                else if (!IsPaneOpen() && indexPath.GetSize() == 0)
                {
                    UpdateIsChildSelected(indexPathFromModel, nullptr); // Update IsChildSelected Property of Parent Chain
                    if (!m_prevIndicator && !m_nextIndicator && m_activeIndicator)
                    {
                        // Remove selection indication if we are not in the middle of an ongoing animation
                        ResetElementAnimationProperties(m_activeIndicator.get(), 0.0f, false /* forAnimation */);
                        m_activeIndicator.set(nullptr);
                    }
                    m_selectionModel.DeselectAt(indexPathFromModel);
                }
            }
        }

        // Re-read: the selection updates above can run a nested selection (e.g. of this item's child) that deselected it.
        if (nvi.IsSelected())
        {
            nvi.IsChildSelected(false);
        }
    }
}

void NavigationView::OnNavigationViewItemExpandedPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    if (auto const nvi = sender.try_as<winrt::NavigationViewItem>())
    {
        if (nvi.IsExpanded())
        {
            RaiseExpandingEvent(nvi);
        }

        ShowHideChildrenItemsRepeater(nvi);

        if (!nvi.IsExpanded())
        {
            RaiseCollapsedEvent(nvi);
        }
    }
}

void NavigationView::RaiseItemInvokedForNavigationViewItem(const winrt::NavigationViewItem& nvi)
{
    winrt::IInspectable nextItem = nullptr;
    auto prevItem = SelectedItem();
    auto parentIR = GetParentItemsRepeaterForContainer(nvi);

    if (auto itemsSourceView = parentIR.ItemsSourceView())
    {
        auto inspectingDataSource = static_cast<InspectingDataSource*>(winrt::get_self<ItemsSourceView>(itemsSourceView));
        auto itemIndex = parentIR.GetElementIndex(nvi);

        // Check that index is NOT -1, meaning it is actually realized
        if (itemIndex != -1)
        {
            // Something went wrong, item might not be realized yet.
            nextItem = inspectingDataSource->GetAt(itemIndex);
        }
    }

    // Determine the recommeded transition direction.
    // Any transitions other than `Default` only apply in top nav scenarios.
    auto recommendedDirection = [this, prevItem, nvi, parentIR]()
    {
        if (IsTopNavigationView() && nvi.SelectsOnInvoked())
        {
            const bool isInOverflow = parentIR == m_topNavRepeaterOverflowView.get();
            if (isInOverflow)
            {
                return NavigationRecommendedTransitionDirection::FromOverflow;
            }
            else if (prevItem)
            {
                return GetRecommendedTransitionDirection(NavigationViewItemBaseOrSettingsContentFromData(prevItem), nvi);
            }
        }
        return NavigationRecommendedTransitionDirection::Default;
    }();

    RaiseItemInvoked(nextItem, IsSettingsItem(nvi) /*isSettings*/, nvi, recommendedDirection);
}

void NavigationView::OnNavigationViewItemInvoked(const winrt::NavigationViewItem& nvi)
{
    m_shouldRaiseItemInvokedAfterSelection = true;

    const bool updateSelection = m_selectionModel && nvi.SelectsOnInvoked();
    if (updateSelection)
    {
        const auto ip = GetIndexPathForContainer(nvi);

        // Determine if we will update collapse/expand which will happen iff the item has children
        if (DoesNavigationViewItemHaveChildren(nvi))
        {
            m_shouldIgnoreUIASelectionRaiseAsExpandCollapseWillRaise = true;
        }
        UpdateSelectionModelSelection(ip);
    }

    // Raise directly only if ChangeSelection has not already consumed this invocation.
    if (m_shouldRaiseItemInvokedAfterSelection)
    {
        m_shouldRaiseItemInvokedAfterSelection = false;
        RaiseItemInvokedForNavigationViewItem(nvi);
    }

    ToggleIsExpandedNavigationViewItem(nvi);
    ClosePaneIfNeccessaryAfterItemIsClicked(nvi);

    if (updateSelection)
    {
        CloseFlyoutIfRequired(nvi);
    }
}

bool NavigationView::IsRootItemsRepeater(const winrt::DependencyObject& element)
{
    if (element)
    {
        return (element == m_topNavRepeater.get() ||
            element == m_leftNavRepeater.get() ||
            element == m_topNavRepeaterOverflowView.get() ||
            element == m_leftNavFooterMenuRepeater.get() ||
            element == m_topNavFooterMenuRepeater.get());
    }
    return false;
}

bool NavigationView::IsRootGridOfFlyout(const winrt::DependencyObject& element)
{
    if (auto grid = element.try_as<winrt::Grid>())
    {
        return grid.Name() == c_flyoutRootGrid;
    }
    return false;
}

winrt::ItemsRepeater NavigationView::GetParentRootItemsRepeaterForContainer(const winrt::NavigationViewItemBase& nvib)
{
    auto parentIR = GetParentItemsRepeaterForContainer(nvib);
    auto currentNvib = nvib;
    while (!IsRootItemsRepeater(parentIR))
    {
        currentNvib = GetParentNavigationViewItemForContainer(currentNvib);
        if (!currentNvib)
        {
            return nullptr;
        }

        parentIR = GetParentItemsRepeaterForContainer(currentNvib);
    }
    return parentIR;
}

winrt::ItemsRepeater NavigationView::GetParentItemsRepeaterForContainer(const winrt::NavigationViewItemBase& nvib)
{
    if (auto parent = winrt::VisualTreeHelper::GetParent(nvib))
    {
        if (auto parentIR = parent.try_as<winrt::ItemsRepeater>())
        {
            return parentIR;
        }
    }
    return nullptr;
}

bool NavigationView::IsContainerInMenuItemsTree(const winrt::NavigationViewItemBase& nvib)
{
    // Same walk as GetIndexPathForContainer: the container must end up under a root menu repeater, directly or through
    // the flyout of a root menu item.
    auto parent = winrt::VisualTreeHelper::GetParent(nvib);
    while (parent)
    {
        if (IsRootItemsRepeater(parent))
        {
            return true;
        }
        if (IsRootGridOfFlyout(parent))
        {
            auto const owner = m_lastItemExpandedIntoFlyout.get();
            return owner && IsRootItemsRepeater(GetParentItemsRepeaterForContainer(owner));
        }
        parent = winrt::VisualTreeHelper::GetParent(parent);
    }
    return false;
}

winrt::NavigationViewItem NavigationView::GetParentNavigationViewItemForContainer(const winrt::NavigationViewItemBase& nvib)
{
    // TODO: This scenario does not find parent items when in a flyout, which causes problems if item if first loaded
    // straight in the flyout. Fix. This logic can be merged with the 'GetIndexPathForContainer' logic below.
    winrt::DependencyObject parent = GetParentItemsRepeaterForContainer(nvib);
    if (!IsRootItemsRepeater(parent))
    {
        while (parent)
        {
            parent = winrt::VisualTreeHelper::GetParent(parent);
            if (auto const nvi = parent.try_as<winrt::NavigationViewItem>())
            {
                return nvi;
            }
        }
    }
    return nullptr;
}

winrt::IndexPath NavigationView::GetIndexPathForContainer(const winrt::NavigationViewItemBase& nvib)
{
    auto path = std::vector<int>();
    bool isInFooterMenu = false;

    winrt::DependencyObject child = nvib;
    auto parent = winrt::VisualTreeHelper::GetParent(child);

    // Search through VisualTree for a root itemsrepeater
    while (parent && !IsRootItemsRepeater(parent) && !IsRootGridOfFlyout(parent))
    {
        if (auto parentIR = parent.try_as<winrt::ItemsRepeater>())
        {
            if (auto childElement = child.try_as<winrt::UIElement>())
            {
                path.insert(path.begin(), parentIR.GetElementIndex(childElement));
            }
        }
        child = parent;
        parent = winrt::VisualTreeHelper::GetParent(parent);
    }

    if (!parent)
    {
        // Explicit menu items can belong to this NavigationView without a visual parent.
        for (int block = 0; block < static_cast<int>(m_selectionModelSource.Size()); block++)
        {
            if (auto const source = m_selectionModelSource.GetAt(block))
            {
                auto const rootPath = IndexPath::CreateFromIndices(std::vector<int>{ block });
                if (auto const itemPath = SearchEntireTreeForIndexPath(source, nvib, rootPath))
                {
                    return itemPath;
                }
            }
        }
        return IndexPath::CreateFromIndices(std::vector<int>{});
    }

    // If the item is in a flyout, then we need to final index of its parent
    if (IsRootGridOfFlyout(parent))
    {
        if (auto const nvi = m_lastItemExpandedIntoFlyout.get())
        {
            child = nvi;
            // The flyout's owner can be a footer item, so continue from the root repeater that actually hosts it.
            auto const ownerRepeater = GetParentItemsRepeaterForContainer(nvi);
            parent = ownerRepeater && (ownerRepeater == m_leftNavFooterMenuRepeater.get() || ownerRepeater == m_topNavFooterMenuRepeater.get()) ?
                ownerRepeater :
                (IsTopNavigationView() ? m_topNavRepeater.get() : m_leftNavRepeater.get());
        }
    }

    // If item is in one of the disconnected ItemRepeaters, account for that in IndexPath calculations
    if (parent == m_topNavRepeaterOverflowView.get() || parent == m_topNavRepeater.get())
    {
        const int indexAtRoot = GetTopLevelIndexForContainer(child.try_as<winrt::UIElement>(), parent.try_as<winrt::ItemsRepeater>());
        if (indexAtRoot == s_itemNotFound)
        {
            return IndexPath::CreateFromIndices(std::vector<int>{});
        }
        path.insert(path.begin(), indexAtRoot);
    }
    else if (auto parentIR = parent.try_as<winrt::ItemsRepeater>())
    {
        path.insert(path.begin(), parentIR.GetElementIndex(child.try_as<winrt::UIElement>()));
    }

    isInFooterMenu = parent == m_leftNavFooterMenuRepeater.get() || parent == m_topNavFooterMenuRepeater.get();

    path.insert(path.begin(), isInFooterMenu ? c_footerMenuBlockIndex : c_mainMenuBlockIndex);

    return IndexPath::CreateFromIndices(path);
}

// Returns the index in the menu items of a container in the primary or overflow repeater, or s_itemNotFound.
int NavigationView::GetTopLevelIndexForContainer(const winrt::UIElement& container, const winrt::ItemsRepeater& repeater)
{
    // While the repeater removes an item, the position of its container is outdated, because the list has already changed. An item that is
    // a NavigationViewItem is its own container, so look for the item itself then.
    if (winrt::get_self<ItemsRepeater>(repeater)->IsProcessingCollectionChange())
    {
        const int index = m_topDataProvider.IndexOf(container);
        if (index != s_itemNotFound)
        {
            return index;
        }
    }

    const auto items = repeater == m_topNavRepeaterOverflowView.get() ? m_topDataProvider.GetOverflowItems() : m_topDataProvider.GetPrimaryItems();
    const int position = repeater.GetElementIndex(container);
    return position >= 0 && position < static_cast<int>(items.Size()) ? m_topDataProvider.IndexOf(items.GetAt(position)) : s_itemNotFound;
}

void NavigationView::OnRepeaterElementPrepared(const winrt::ItemsRepeater& ir, const winrt::ItemsRepeaterElementPreparedEventArgs& args)
{
    if (auto nvib = args.Element().try_as<winrt::NavigationViewItemBase>())
    {
        auto nvibImpl = winrt::get_self<NavigationViewItemBase>(nvib);
        nvibImpl->SetNavigationViewParent(*this);
        nvibImpl->IsTopLevelItem(IsTopLevelItem(nvib));
        nvibImpl->IsInNavigationViewOwnedRepeater(true);

        // Visual state info propagation
        auto position = [this, ir]()
        {
            if (IsTopNavigationView())
            {
                if (ir == m_topNavRepeater.get())
                {
                    return NavigationViewRepeaterPosition::TopPrimary;
                }
                if (ir == m_topNavFooterMenuRepeater.get())
                {
                    return NavigationViewRepeaterPosition::TopFooter;
                }
                return NavigationViewRepeaterPosition::TopOverflow;
            }
            if (ir == m_leftNavFooterMenuRepeater.get())
            {
                return NavigationViewRepeaterPosition::LeftFooter;
            }
            return NavigationViewRepeaterPosition::LeftNav;
        }();
        nvibImpl->Position(position);

        if (auto const parentNVI = GetParentNavigationViewItemForContainer(nvib))
        {
            auto const parentNVIImpl = winrt::get_self<NavigationViewItem>(parentNVI);
            const auto itemDepth = parentNVIImpl->ShouldRepeaterShowInFlyout() ? 0 : parentNVIImpl->Depth() + 1;
            nvibImpl->Depth(itemDepth);
        }
        else
        {
            nvibImpl->Depth(0);
        }

        // Apply any custom container styling
        ApplyCustomMenuItemContainerStyling(nvib, ir, args.Index());

        SetNavigationViewItemBaseRevokers(nvib);

        if (auto nvi = args.Element().try_as<winrt::NavigationViewItem>())
        {
            // Propagate depth to children items if they exist
            const auto childDepth = [position, nvibImpl]()
            {
                if (position == NavigationViewRepeaterPosition::TopPrimary)
                {
                    return 0;
                }
                return nvibImpl->Depth() + 1;

            }();
            winrt::get_self<NavigationViewItem>(nvi)->PropagateDepthToChildren(childDepth);

            auto item = MenuItemFromContainer(nvi);

            // A new or recycled container (e.g. after a PaneDisplayMode switch re-sources the repeaters) doesn't know
            // whether its item is selected or an ancestor of the selected item, so recompute both flags from the
            // selection model in one pass. Sync IsSelected before hooking revokers so stale state neither leaks
            // nor fires spurious selection-model updates, while preserving both {Binding} and compiled {x:Bind}
            // IsSelected bindings.
            const bool isInMenuTree = IsContainerInMenuItemsTree(nvi);
            auto selectionState = isInMenuTree ? ComputePreparedContainerSelectionState(nvi, ir, args.Index()) : PreparedContainerSelectionState{};

            // If the template binds IsSelected with {x:Bind}, the binding has set it for this item by now, or will in a later x:Phase.
            if (item && item != nvi && isInMenuTree &&
                nvi.IsSelected() != selectionState.isSelected && !nvibImpl->IsSelectedSetForCurrentItem())
            {
                if (ItemsRepeater::GetVirtualizationInfo(nvi)->Phase() > 0)
                {
                    SyncIsSelectedAfterPhasing(nvi);
                }
                else
                {
                    const auto generation = m_selectionChangeGeneration;
                    nvi.IsSelected(selectionState.isSelected);
                    if (m_selectionChangeGeneration != generation)
                    {
                        selectionState = ComputePreparedContainerSelectionState(nvi, ir, args.Index());
                    }
                }
            }

            SetNavigationViewItemRevokers(nvi);

            if (nvi.IsChildSelected() != selectionState.isChildSelected)
            {
                nvi.IsChildSelected(selectionState.isChildSelected);
            }

            const auto generation = m_selectionChangeGeneration;
            const auto selectedItem = SelectedItem();
            const bool isSelectedItem =
                (selectedItem == item) ||
                (item && item.try_as<winrt::IPropertyValue>() && m_selectionModel && winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(item));

            if (generation == m_selectionChangeGeneration && isSelectedItem)
            {
                if (!nvi.IsSelected())
                {
                    if (IsContainerTheSelectedItemInTheSelectionModel(nvi) &&
                        generation == m_selectionChangeGeneration &&
                        SelectedItem() == selectedItem)
                    {
                        nvi.IsSelected(true);
                    }
                }

                if (generation == m_selectionChangeGeneration && SelectedItem() == selectedItem && IsVisible(nvi))
                {
                    if (m_isSelectionChangedPending && m_pendingSelectionChangedItem)
                    {
                        MUX_ASSERT(m_pendingSelectionChangedItem == item ||
                            (item && item.try_as<winrt::IPropertyValue>() && m_selectionModel && winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(item)));
                    }

                    m_selectedItemLayoutUpdatedRevoker = nvi.LayoutUpdated(winrt::auto_revoke, { this, &NavigationView::OnSelectedItemLayoutUpdated });
                }
            }
        }
    }
}

void NavigationView::ApplyCustomMenuItemContainerStyling(const winrt::NavigationViewItemBase& nvib, const winrt::ItemsRepeater& ir, int index)
{
    if (auto menuItemContainerStyle = MenuItemContainerStyle())
    {
        nvib.Style(menuItemContainerStyle);
    }
    else if (auto menuItemContainerStyleSelector = MenuItemContainerStyleSelector())
    {
        if (auto itemsSourceView = ir.ItemsSourceView())
        {
            if (auto item = itemsSourceView.GetAt(index))
            {
                if (auto selectedStyle = menuItemContainerStyleSelector.SelectStyle(item, nvib))
                {
                    nvib.Style(selectedStyle);
                }
            }
        }
    }
}

void NavigationView::OnRepeaterElementClearing(const winrt::ItemsRepeater& ir, const winrt::ItemsRepeaterElementClearingEventArgs& args)
{
    if (auto nvib = args.Element().try_as<winrt::NavigationViewItemBase>())
    {
        auto const nvibImpl = winrt::get_self<NavigationViewItemBase>(nvib);
        nvibImpl->Depth(0);
        nvibImpl->IsTopLevelItem(false);
        nvibImpl->IsInNavigationViewOwnedRepeater(false);
        ClearNavigationViewItemBaseRevokers(nvib);
    }
}

// Hook up the Settings Item Invoked event listener
void NavigationView::CreateAndHookEventsToSettings()
{
    if (!m_settingsItem)
    {
        return;
    }

    auto const settingsItem = m_settingsItem.get();
    auto const settingsIcon = winrt::AnimatedIcon();
    settingsIcon.Source(winrt::AnimatedSettingsVisualSource());
    auto const settingsFallbackIcon = winrt::SymbolIconSource();
    settingsFallbackIcon.Symbol(winrt::Symbol::Setting);
    settingsIcon.FallbackIconSource(settingsFallbackIcon);
    settingsItem.Icon(settingsIcon);

    // Do localization for settings item label and Automation Name
    auto localizedSettingsName = ResourceAccessor::GetLocalizedStringResource(SR_SettingsButtonName);
    winrt::AutomationProperties::SetName(settingsItem, localizedSettingsName);
    settingsItem.Tag(box_value(c_settingsItemTag));
    UpdateSettingsItemToolTip();

    // Add the name only in case of horizontal nav
    if (!IsTopNavigationView())
    {
        settingsItem.Content(box_value(localizedSettingsName));
    }
    else
    {
        settingsItem.Content(nullptr);
    }

    // hook up SettingsItem
    SetValue(s_SettingsItemProperty, settingsItem);
}

winrt::Size NavigationView::MeasureOverride(winrt::Size const& availableSize)
{
    if (IsTopNavigationView() && IsTopPrimaryListVisible())
    {
        if (availableSize.Width == std::numeric_limits<float>::infinity())
        {
            // We have infinite space, so move all items to primary list
            m_topDataProvider.MoveAllItemsToPrimaryList();
        }
        else
        {
            HandleTopNavigationMeasureOverride(availableSize);
#ifdef DEBUG
            if (m_topDataProvider.Size() > 0)
            {
                // We should always have at least one item in primary.
                MUX_ASSERT(m_topDataProvider.GetPrimaryItems().Size() > 0);
            }
#endif // DEBUG
        }
    }

    m_layoutUpdatedToken.revoke();
    m_layoutUpdatedToken = LayoutUpdated(winrt::auto_revoke, { this, &NavigationView::OnLayoutUpdated });

    const double previousMeasureAvailableHeight = m_lastMeasureAvailableHeight;
    m_lastMeasureAvailableHeight = availableSize.Height;
    const bool isHeightUnconstrained = availableSize.Height == std::numeric_limits<float>::infinity();
    // Also update when only a finite height changes: a non-Stretch NavigationView can keep its size under the old menu
    // limit, so neither SizeChanged handler would refresh it.
    if (m_isHeightUnconstrained != isHeightUnconstrained || previousMeasureAvailableHeight != m_lastMeasureAvailableHeight)
    {
        m_isHeightUnconstrained = isHeightUnconstrained;
        // Runs before the pane is measured below, so the new limits apply to this pass.
        UpdatePaneLayout();
    }

    return __super::MeasureOverride(availableSize);
}

void NavigationView::OnLayoutUpdated(const winrt::IInspectable& sender, const winrt::IInspectable& e)
{
    // We only need to handle once after MeasureOverride, so revoke the token.
    m_layoutUpdatedToken.revoke();

    // In topnav, when an item in overflow menu is clicked, the animation is delayed because that item is not move to primary list yet.
    // And it depends on LayoutUpdated to re-play the animation. m_lastSelectedItemPendingAnimationInTopNav is the last selected overflow item.
    if (auto lastSelectedItemInTopNav = m_lastSelectedItemPendingAnimationInTopNav.get())
    {
        m_lastSelectedItemPendingAnimationInTopNav.set(nullptr);
        AnimateSelectionChanged(lastSelectedItemInTopNav);
    }

    if (m_OrientationChangedPendingAnimation)
    {
        if (!SelectedItem())
        {
            // The selection was cleared after the PaneDisplayMode change, so there's nothing to restore. Don't consult the
            // selection model here: it can still hold an old index path.
            m_OrientationChangedPendingAnimation = false;
            AnimateSelectionChanged(nullptr);
        }
        // Layout can run before the new pane has realized the selected item's container, e.g. while the NavigationView is in a
        // collapsed subtree. Keep the restore pending then; MeasureOverride hooks this handler again on the next measure.
        else if (FindLowestLevelContainerToDisplaySelectionIndicator() || NavigationViewItemOrSettingsContentFromData(SelectedItem()))
        {
            m_OrientationChangedPendingAnimation = false;
            AnimateSelectionChangedToSelectedItem();
        }
    }
}

void NavigationView::OnSelectionIndicatorReplaced(const winrt::UIElement& oldIndicator, const winrt::UIElement& newIndicator)
{
    // An item that shows the selection indicator got a new template, e.g. because its presenter style switched between the
    // Left and Top pane styles after a PaneDisplayMode change. The new indicator starts hidden. If no pending PaneDisplayMode
    // animation is going to pick it up, move the indicator state over now so the selected item doesn't lose its indicator.
    if (!oldIndicator || oldIndicator == newIndicator || oldIndicator != m_activeIndicator.get() || m_OrientationChangedPendingAnimation)
    {
        return;
    }

    // The running selection animation targets the old indicator's visual, so finish it first; otherwise the outgoing
    // indicator keeps animating next to the replacement.
    if (m_prevIndicator || m_nextIndicator)
    {
        OnAnimationComplete(nullptr, nullptr);
        if (oldIndicator != m_activeIndicator.get())
        {
            // An Opacity callback selected another item.
            return;
        }
    }
    m_activeIndicator.set(newIndicator);
    ResetElementAnimationProperties(newIndicator, 1.0f, false /* forAnimation */);
}

void NavigationView::OnSizeChanged(winrt::IInspectable const& /*sender*/, winrt::SizeChangedEventArgs const& args)
{
    const auto width = args.NewSize().Width;
    UpdateOpenPaneLength(width);
    UpdateAdaptiveLayout(width);
    UpdateTitleBarPadding();
    UpdateBackAndCloseButtonsVisibility();
    UpdatePaneLayout();
}

void NavigationView::OnItemsContainerSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args)
{
    UpdatePaneLayout();
}

void NavigationView::OnRootSplitViewSizeChanged(const winrt::IInspectable& /*sender*/, const winrt::SizeChangedEventArgs& args)
{
    UpdateRootSplitViewClip(args.NewSize());
}

// A retemplated or generic.xaml SplitView's pane transitions give its content its final size and then slide it
// in with a render transform, so for the first frames of a close the content extends past the SplitView (#10983).
// Clip RootSplitView horizontally to its own bounds. The rect extends one height above and below so that vertical
// overflow (e.g. focus visuals at the top/bottom edges) is not cut off.
void NavigationView::UpdateRootSplitViewClip(winrt::Size const& size)
{
    if (auto splitView = m_rootSplitView.get())
    {
        auto clip = m_rootSplitViewClip.get();
        const auto localClip = splitView.ReadLocalValue(winrt::UIElement::ClipProperty());
        const bool ownsClip = clip && localClip && localClip.try_as<winrt::RectangleGeometry>() == clip;

        if (!ownsClip)
        {
            // Only install our clip if nothing else provides one: no local value, Binding or TemplateBinding
            // (ReadLocalValue returns the expression, or null for a TemplateBinding) and no style/VSM value.
            if (localClip != winrt::DependencyProperty::UnsetValue() || splitView.Clip())
            {
                return;
            }

            clip = winrt::RectangleGeometry{};
            m_rootSplitViewClip.set(clip);
        }

        clip.Rect({ 0.0f, -size.Height, size.Width, size.Height * 3.0f });

        if (!ownsClip)
        {
            splitView.Clip(clip);
        }
    }
}

void NavigationView::UpdateOpenPaneLength(double width)
{
    if (!IsTopNavigationView() && m_rootSplitView)
    {
        const auto newOpenPaneLength = std::max(0.0, std::min(width, OpenPaneLength()));
        const bool openPaneLengthChanged = m_OpenPaneLength != newOpenPaneLength;
        m_OpenPaneLength = newOpenPaneLength;

        const auto templateSettings = GetTemplateSettings();
        templateSettings->OpenPaneLength(m_OpenPaneLength);

        // With a PaneTitle, UpdatePaneToggleSize stretches TogglePaneButton to m_OpenPaneLength.
        if (openPaneLengthChanged)
        {
            UpdatePaneToggleSize();
        }
    }
}

// forceSetDisplayMode: On first call to SetDisplayMode, force setting to initial values
void NavigationView::UpdateAdaptiveLayout(double width, bool forceSetDisplayMode)
{
    // In top nav, there is no adaptive pane layout
    if (IsTopNavigationView())
    {
        return;
    }

    if (!m_rootSplitView)
    {
        return;
    }

    // If we decide we want it to animate open/closed when you resize the
    // window we'll have to change how we figure out the initial state
    // instead of this:
    m_initialListSizeStateSet = false; // see UpdateIsClosedCompact()

    winrt::NavigationViewDisplayMode displayMode = winrt::NavigationViewDisplayMode::Compact;

    const auto paneDisplayMode = PaneDisplayMode();
    if (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::Auto)
    {
        if (width >= ExpandedModeThresholdWidth())
        {
            displayMode = winrt::NavigationViewDisplayMode::Expanded;
        }
        else if (width > 0 && width < CompactModeThresholdWidth())
        {
            displayMode = winrt::NavigationViewDisplayMode::Minimal;
        }
    }
    else if (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::Left)
    {
        displayMode = winrt::NavigationViewDisplayMode::Expanded;
    }
    else if (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::LeftCompact)
    {
        displayMode = winrt::NavigationViewDisplayMode::Compact;
    }
    else if (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::LeftMinimal)
    {
        displayMode = winrt::NavigationViewDisplayMode::Minimal;
    }
    else
    {
        MUX_FAIL_FAST();
    }

    if (!forceSetDisplayMode && m_InitialNonForcedModeUpdate) {
        if (displayMode == winrt::NavigationViewDisplayMode::Minimal ||
            displayMode == winrt::NavigationViewDisplayMode::Compact) {
            ClosePane();
        }
        m_InitialNonForcedModeUpdate = false;
    }

    const auto previousMode = DisplayMode();
    SetDisplayMode(displayMode, forceSetDisplayMode);

    if (displayMode == winrt::NavigationViewDisplayMode::Expanded && IsPaneVisible())
    {
        if (!m_wasForceClosed)
        {
            OpenPane();
        }
    }

    if (previousMode == winrt::NavigationViewDisplayMode::Expanded
        && displayMode == winrt::NavigationViewDisplayMode::Compact)
    {
        m_initialListSizeStateSet = false;
        ClosePane();
    }

    if (displayMode == winrt::NavigationViewDisplayMode::Minimal)
    {
        ClosePane();
    }
}

void NavigationView::UpdatePaneLayout()
{
    if (!IsTopNavigationView())
    {
        if (m_isHeightUnconstrained)
        {
            // With unlimited height the pane rows size to their content, so there is no height to share between the
            // menu and footer items. The limits below are computed from the current row height, which here comes from
            // the content itself: capping the menu at it would only let it grow a few pixels per layout pass while it
            // expands (#8291).
            if (const auto& menuItemsScrollViewer = m_menuItemsScrollViewer.get())
            {
                menuItemsScrollViewer.ClearValue(winrt::FrameworkElement::MaxHeightProperty());
            }
            if (const auto& footerItemsScrollViewer = m_footerItemsScrollViewer.get())
            {
                footerItemsScrollViewer.ClearValue(winrt::FrameworkElement::MaxHeightProperty());
            }
            winrt::VisualStateManager::GoToState(*this, c_separatorCollapsedStateName, false);
            return;
        }

        const auto totalAvailableHeight = [this]() {
            if (const auto &paneContentRow = m_itemsContainerRow.get())
            {
                const double itemsContainerMargin = [this]() {
                    if (const auto itemsContainer = m_itemsContainer.get())
                    {
                        const auto margin = itemsContainer.Margin();
                        return margin.Top + margin.Bottom;
                    }
                    return 0.0;
                }();
                // When NavigationView is arranged shorter than it was offered (VerticalAlignment Top/Center/Bottom), the
                // row is only as tall as its content. Count the unused height too, otherwise the cap below would only let
                // the menu grow a few pixels per layout pass (#8291).
                const double actualHeight = ActualHeight();
                const double unusedHeight = actualHeight > 0 ? std::max(0.0, m_lastMeasureAvailableHeight - actualHeight) : 0.0;
                return paneContentRow.ActualHeight() + unusedHeight - itemsContainerMargin;
            }
            return 0.0;
        }();

        // Only continue if we have a positive amount of space to manage.
        if (totalAvailableHeight > 0)
        {
            const auto heightForMenuItems = [this, totalAvailableHeight]() {
                
                // We need this value more than twice, so cache it.
                const auto totalAvailableHeightHalf = totalAvailableHeight / 2;
                
                if (const auto& footerItemsScrollViewer = m_footerItemsScrollViewer.get())
                {
                    if (const auto& footerItemsRepeater = m_leftNavFooterMenuRepeater.get())
                    {
                        if (const auto& menuItems = m_leftNavRepeater.get())
                        {
                            const auto footersDesiredHeight = [this, footerItemsRepeater]() {
                                double footerItemsRepeaterTopBottomMargin = 0.0;
                                if (footerItemsRepeater.Visibility() == winrt::Visibility::Visible)
                                {
                                    const auto footerItemsRepeaterMargin = footerItemsRepeater.Margin();
                                    footerItemsRepeaterTopBottomMargin = footerItemsRepeaterMargin.Top + footerItemsRepeaterMargin.Bottom;
                                }
                                auto footerItemsDesiredHeight = LayoutUtils::MeasureAndGetDesiredHeightFor(footerItemsRepeater, LayoutUtils::c_infSize);
                                return footerItemsDesiredHeight + footerItemsRepeaterTopBottomMargin;
                            }();

                            const auto paneFooterActualHeight = [this]() {
                                if (const auto& paneFooter = m_leftNavFooterContentBorder.get())
                                {
                                    double paneFooterTopBottomMargin = 0.0;
                                    if (paneFooter.Visibility() == winrt::Visibility::Visible)
                                    {
                                        const auto paneFooterMargin = paneFooter.Margin();
                                        paneFooterTopBottomMargin = paneFooterMargin.Top + paneFooterMargin.Bottom;
                                    }
                                    return paneFooter.ActualHeight() + paneFooterTopBottomMargin;
                                }
                                return 0.0;
                            }();

                            // This is the value computed during the measure pass of the layout process. This will be the value used to determine
                            // the partition logic between menuItems and footerGroup, since the ActualHeight may be taller if there's more space.
                            const auto menuItemsDesiredHeight = menuItems.DesiredSize().Height;

                            // This is what the height ended up being, so will be the value that is used to calculate the partition
                            // between menuItems and footerGroup.
                            const auto menuItemsActualHeight = [this, menuItems]() {
                                double menuItemsTopBottomMargin = 0.0;
                                if (menuItems.Visibility() == winrt::Visibility::Visible)
                                {
                                    const auto menuItemsMargin = menuItems.Margin();
                                    menuItemsTopBottomMargin = menuItemsMargin.Top + menuItemsMargin.Bottom;
                                }
                                return menuItems.ActualHeight() + menuItemsTopBottomMargin;
                            }();

                            // Footer and PaneFooter are included in the footerGroup to calculate available height for menu items.
                            const auto footerGroupDesiredHeight = footersDesiredHeight + paneFooterActualHeight;

                            if (m_footerItemsSource.Count() == 0 && !IsSettingsVisible())
                            {
                                winrt::VisualStateManager::GoToState(*this, c_separatorCollapsedStateName, false);
                                return totalAvailableHeight;
                            }
                            else if (m_menuItemsSource.Count() == 0)
                            {
                                footerItemsScrollViewer.MaxHeight(totalAvailableHeight);
                                winrt::VisualStateManager::GoToState(*this, c_separatorCollapsedStateName, false);
                                return 0.0;
                            }
                            else if (totalAvailableHeight >= menuItemsDesiredHeight + footerGroupDesiredHeight)
                            {
                                // We have enough space for two so let everyone get as much as they need.
                                footerItemsScrollViewer.MaxHeight(footersDesiredHeight);
                                winrt::VisualStateManager::GoToState(*this, c_separatorCollapsedStateName, false);
                                return totalAvailableHeight - footerGroupDesiredHeight;
                            }
                            else if (menuItemsActualHeight <= totalAvailableHeightHalf)
                            {
                                // Footer items exceed over the half, so let's limit them.
                                footerItemsScrollViewer.MaxHeight(totalAvailableHeight - menuItemsActualHeight);
                                winrt::VisualStateManager::GoToState(*this, c_separatorVisibleStateName,false);
                                return menuItemsActualHeight;
                            }
                            else if (footerGroupDesiredHeight <= totalAvailableHeightHalf)
                            {
                                // Menu items exceed over the half, so let's limit them.
                                footerItemsScrollViewer.MaxHeight(footersDesiredHeight);
                                winrt::VisualStateManager::GoToState(*this, c_separatorVisibleStateName, false);
                                return totalAvailableHeight - footerGroupDesiredHeight;
                            }
                            else
                            {
                                // Both are more than half the height, so split evenly.
                                footerItemsScrollViewer.MaxHeight(totalAvailableHeightHalf);
                                winrt::VisualStateManager::GoToState(*this, c_separatorVisibleStateName, false);
                                return totalAvailableHeightHalf;
                            }
                        }
                        else if (totalAvailableHeight >= footerItemsRepeater.ActualHeight())
                        {
                            // Couldn't determine the menuItems.
                            // Let's just take all the height and let the other repeater deal with it.
                            return totalAvailableHeight - footerItemsRepeater.ActualHeight();
                        }
                    }
                    // We have no idea how much space to occupy as we are not able to get the size of the footer repeater.
                    // Stick with 50% as backup.
                    footerItemsScrollViewer.MaxHeight(totalAvailableHeightHalf);
                }
                // We couldn't find a good strategy, so limit to 50% percent for the menu items.
                return totalAvailableHeightHalf;
            }();
            // Footer items should have precedence as that usually contains very
            // important items such as settings or the profile.

            if (const auto& menuItemsScrollViewer = m_menuItemsScrollViewer.get())
            {
                // Update max height for menu items.
                menuItemsScrollViewer.MaxHeight(heightForMenuItems);
            }
        }
    }
}

void NavigationView::OnPaneToggleButtonClick(const winrt::IInspectable& /*sender*/, const winrt::RoutedEventArgs& /*args*/)
{
    if (IsPaneOpen())
    {
        m_wasForceClosed = true;
        ClosePane();
    }
    else
    {
        m_wasForceClosed = false;
        OpenPane();
    }

    // The pane toggle button only swaps its AutomationProperties.Name between its open and closed
    // states, which a screen reader announces on focus but not when the user activates the button.
    // Raise a UIA notification so the new pane state is announced when the user toggles it.
    AnnouncePaneOpenStateChange();
}

void NavigationView::OnPaneSearchButtonClick(const winrt::IInspectable& /*sender*/, const winrt::RoutedEventArgs& /*args*/)
{
    m_wasForceClosed = false;
    OpenPane();

    if (auto autoSuggestBox = AutoSuggestBox())
    {
        autoSuggestBox.Focus(winrt::FocusState::Keyboard);
    }
}

void NavigationView::OnPaneTitleHolderSizeChanged(const winrt::IInspectable& /*sender*/, const winrt::SizeChangedEventArgs& /*args*/)
{
    UpdateBackAndCloseButtonsVisibility();
}

void NavigationView::OpenPane()
{
    auto scopeGuard = gsl::finally([this]()
        {
            m_isOpenPaneForInteraction = false;
        });
    m_isOpenPaneForInteraction = true;
    IsPaneOpen(true);
}

// Call this when you want an uncancellable close
void NavigationView::ClosePane()
{
    auto scopeGuard = gsl::finally([this]()
        {
            m_isOpenPaneForInteraction = false;
        });
    m_isOpenPaneForInteraction = true;
    IsPaneOpen(false); // the SplitView is two-way bound to this value
}

// Call this when NavigationView itself is going to trigger a close
// where you will stop the close if the cancel is triggered
bool NavigationView::AttemptClosePaneLightly()
{
    bool pendingPaneClosingCancel = false;

    auto eventArgs = winrt::make_self<NavigationViewPaneClosingEventArgs>();
    m_paneClosingEventSource(*this, *eventArgs);
    pendingPaneClosingCancel = eventArgs->Cancel();

    if (!pendingPaneClosingCancel || m_wasForceClosed)
    {
        m_blockNextClosingEvent = true;
        ClosePane();

        // This path handles closing the pane via the light-dismiss keyboard gestures
        // (Alt+Left, GoBack, XButton1). Like the pane toggle button, these are explicit
        // user actions, so announce the new state for screen readers. Resize/adaptive
        // layout never routes through here, so no resize noise is introduced.
        AnnouncePaneOpenStateChange();
        return true;
    }

    return false;
}

void NavigationView::OnSplitViewClosedCompactChanged(const winrt::DependencyObject& /*sender*/, const winrt::DependencyProperty& args)
{
    if (args == winrt::SplitView::IsPaneOpenProperty() ||
        args == winrt::SplitView::DisplayModeProperty())
    {
        UpdateIsClosedCompact();
    }
}

void NavigationView::OnSplitViewPaneClosed(const winrt::DependencyObject& /*sender*/, const winrt::IInspectable& obj)
{
    m_paneClosedEventSource(*this, nullptr);
}

void NavigationView::OnSplitViewPaneClosing(const winrt::DependencyObject& /*sender*/, const winrt::SplitViewPaneClosingEventArgs& args)
{
    bool pendingPaneClosingCancel = false;
    if (m_paneClosingEventSource)
    {
        if (!m_blockNextClosingEvent) // If this is true, we already sent one out "manually" and don't need to forward SplitView's event
        {
            auto eventArgs = winrt::make_self<NavigationViewPaneClosingEventArgs>();
            eventArgs->SplitViewClosingArgs(args);
            m_paneClosingEventSource(*this, *eventArgs);
            pendingPaneClosingCancel = eventArgs->Cancel();
        }
        else
        {
            m_blockNextClosingEvent = false;
        }
    }

    if (!pendingPaneClosingCancel) // will be set in above event!
    {
        if (auto splitView = m_rootSplitView.get())
        {
            if (auto paneList = m_leftNavRepeater.get())
            {
                if (splitView.DisplayMode() == winrt::SplitViewDisplayMode::CompactOverlay || splitView.DisplayMode() == winrt::SplitViewDisplayMode::CompactInline)
                {
                    winrt::VisualStateManager::GoToState(*this, L"ListSizeCompact", true /*useTransitions*/);
                    UpdatePaneToggleSize();
                }
            }
        }
    }
}

void NavigationView::OnSplitViewPaneOpened(const winrt::DependencyObject& /*sender*/, const winrt::IInspectable& obj)
{
    m_paneOpenedEventSource(*this, nullptr);
}

void NavigationView::OnSplitViewPaneOpening(const winrt::DependencyObject& /*sender*/, const winrt::IInspectable& obj)
{
    if (m_leftNavRepeater)
    {
        winrt::VisualStateManager::GoToState(*this, L"ListSizeFull", true /*useTransitions*/);
    }

    m_paneOpeningEventSource(*this, nullptr);
}

void NavigationView::UpdateIsClosedCompact()
{
    if (auto splitView = m_rootSplitView.get())
    {
        // Check if the pane is closed and if the splitview is in either compact mode.
        const auto splitViewDisplayMode = splitView.DisplayMode();
        m_isClosedCompact = !splitView.IsPaneOpen() && (splitViewDisplayMode == winrt::SplitViewDisplayMode::CompactOverlay || splitViewDisplayMode == winrt::SplitViewDisplayMode::CompactInline);
        winrt::VisualStateManager::GoToState(*this, m_isClosedCompact ? L"ClosedCompact" : L"NotClosedCompact", true /*useTransitions*/);

        // Set the initial state of the list size
        if (!m_initialListSizeStateSet)
        {
            m_initialListSizeStateSet = true;
            winrt::VisualStateManager::GoToState(*this, m_isClosedCompact ? L"ListSizeCompact" : L"ListSizeFull", true /*useTransitions*/);
        }

        UpdateTitleBarPadding();
        UpdateBackAndCloseButtonsVisibility();
        UpdatePaneTitleMargins();
        UpdatePaneToggleSize();
    }
}

void NavigationView::UpdatePaneButtonsWidths()
{
    const auto templateSettings = GetTemplateSettings();

    const auto newButtonWidths = [this]()
    {
        return CompactPaneLength();
    }();

    const bool paneToggleButtonWidthChanged = templateSettings->PaneToggleButtonWidth() != newButtonWidths;

    templateSettings->PaneToggleButtonWidth(newButtonWidths);
    templateSettings->SmallerPaneToggleButtonWidth(std::max(0.0, newButtonWidths - 8));

    // UpdatePaneToggleSize copies PaneToggleButtonWidth into TogglePaneButton.Width. It can run before this
    // template setting is first initialized (still 0), so re-apply it when the width changes.
    if (paneToggleButtonWidthChanged)
    {
        UpdatePaneToggleSize();
    }
}

void NavigationView::OnBackButtonClicked(const winrt::IInspectable& sender, const winrt::RoutedEventArgs& args)
{
    auto eventArgs = winrt::make_self<NavigationViewBackRequestedEventArgs>();
    m_backRequestedEventSource(*this, *eventArgs);
}

bool NavigationView::IsOverlay()
{
    if (auto splitView = m_rootSplitView.get())
    {
        return splitView.DisplayMode() == winrt::SplitViewDisplayMode::Overlay;
    }
    else
    {
        return false;
    }
}

bool NavigationView::IsLightDismissible()
{
    if (auto splitView = m_rootSplitView.get())
    {
        return splitView.DisplayMode() != winrt::SplitViewDisplayMode::Inline && splitView.DisplayMode() != winrt::SplitViewDisplayMode::CompactInline;
    }
    else
    {
        return false;
    }
}

bool NavigationView::ShouldShowBackButton()
{
    if (m_backButton)
    {
        if (DisplayMode() == winrt::NavigationViewDisplayMode::Minimal && IsPaneOpen())
        {
            return false;
        }

        return ShouldShowBackOrCloseButton();
    }

    return false;
}

bool NavigationView::ShouldShowCloseButton()
{
    if (m_backButton && m_closeButton)
    {
        if (!IsPaneOpen())
        {
            return false;
        }

        const auto paneDisplayMode = PaneDisplayMode();

        if (paneDisplayMode != winrt::NavigationViewPaneDisplayMode::LeftMinimal &&
            (paneDisplayMode != winrt::NavigationViewPaneDisplayMode::Auto || DisplayMode() != winrt::NavigationViewDisplayMode::Minimal))
        {
            return false;
        }

        return ShouldShowBackOrCloseButton();
    }

    return false;
}

bool NavigationView::ShouldShowBackOrCloseButton()
{
    const auto visibility = IsBackButtonVisible();
    return (visibility == winrt::NavigationViewBackButtonVisible::Visible || (visibility == winrt::NavigationViewBackButtonVisible::Auto && !SharedHelpers::IsOnXbox()));
}

// The automation name and tooltip for the pane toggle button changes depending on whether it is open or closed
// put the logic here as it will be called in a couple places
void NavigationView::SetPaneToggleButtonAutomationName()
{
    winrt::hstring navigationName;
    if (IsPaneOpen())
    {
        navigationName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationButtonOpenName);
    }
    else
    {
        navigationName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationButtonClosedName);
    }

    if (auto paneToggleButton = m_paneToggleButton.get())
    {
        winrt::AutomationProperties::SetName(paneToggleButton, navigationName);
        auto toolTip = winrt::ToolTip();
        toolTip.Content(box_value(navigationName));
        winrt::ToolTipService::SetToolTip(paneToggleButton, toolTip);
    }
}

void NavigationView::AnnouncePaneOpenStateChange()
{
    auto peer = winrt::FrameworkElementAutomationPeer::FromElement(*this);
    if (!peer)
    {
        peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(*this);
    }

    if (peer)
    {
        const auto isPaneOpen = IsPaneOpen();
        peer.RaiseNotificationEvent(
            winrt::AutomationNotificationKind::ActionCompleted,
            winrt::AutomationNotificationProcessing::ImportantMostRecent,
            ResourceAccessor::GetLocalizedStringResource(isPaneOpen ? SR_NavigationViewPaneOpenedNotification : SR_NavigationViewPaneClosedNotification),
            L"NavigationViewPaneOpenStateChangedActivityId");
    }
}

void NavigationView::UpdateSettingsItemToolTip()
{
    if (auto settingsItem = m_settingsItem.get())
    {
        if (!IsTopNavigationView() && IsPaneOpen())
        {
            winrt::ToolTipService::SetToolTip(settingsItem, nullptr);
        }
        else
        {
            auto localizedSettingsName = ResourceAccessor::GetLocalizedStringResource(SR_SettingsButtonName);
            auto toolTip = winrt::ToolTip();
            toolTip.Content(box_value(localizedSettingsName));
            winrt::ToolTipService::SetToolTip(settingsItem, toolTip);
        }
    }
}

// Updates the PaneTitleHolder.Visibility and PaneTitleTextBlock.Parent properties based on the PaneDisplayMode, PaneTitle and IsPaneToggleButtonVisible properties.
void NavigationView::UpdatePaneTitleFrameworkElementParents()
{
    if (auto&& paneTitleHolderFrameworkElement = m_paneTitleHolderFrameworkElement.get())
    {
        const auto isPaneToggleButtonVisible = IsPaneToggleButtonVisible();
        const auto isTopNavigationView = IsTopNavigationView();
        const auto paneTitleSize = PaneTitle().size();

        m_isLeftPaneTitleEmpty = (isPaneToggleButtonVisible ||
            isTopNavigationView ||
            paneTitleSize == 0 ||
            (PaneDisplayMode() == winrt::NavigationViewPaneDisplayMode::LeftMinimal && !IsPaneOpen()));

        paneTitleHolderFrameworkElement.Visibility(m_isLeftPaneTitleEmpty ? winrt::Visibility::Collapsed : winrt::Visibility::Visible);

        if (auto&& paneTitleFrameworkElement = m_paneTitleFrameworkElement.get())
        {
            const auto paneTitleTopPane = m_paneTitleOnTopPane.get();

            const auto first = SetPaneTitleFrameworkElementParent(m_paneToggleButton.get(), paneTitleFrameworkElement, isTopNavigationView || !isPaneToggleButtonVisible);
            const auto second = SetPaneTitleFrameworkElementParent(m_paneTitlePresenter.get(), paneTitleFrameworkElement, isTopNavigationView || isPaneToggleButtonVisible);
            const auto third = SetPaneTitleFrameworkElementParent(paneTitleTopPane, paneTitleFrameworkElement, !isTopNavigationView || isPaneToggleButtonVisible);
            first ? first() : second ? second() : third ? third() : []() {}();

            if (paneTitleTopPane)
            {
                paneTitleTopPane.Visibility(third && paneTitleSize != 0 ? winrt::Visibility::Visible : winrt::Visibility::Collapsed);
            }
        }
    }
}

std::function<void()> NavigationView::SetPaneTitleFrameworkElementParent(const winrt::ContentControl& parent, const winrt::FrameworkElement& paneTitle, bool shouldNotContainPaneTitle)
{
    if (parent)
    {
        if ((parent.Content() == paneTitle) == shouldNotContainPaneTitle)
        {
            if (shouldNotContainPaneTitle)
            {
                parent.Content(nullptr);
            }
            else
            {
                return [parent, paneTitle]() { parent.Content(paneTitle); };
            }
        }
    }
    return nullptr;
}

winrt::float2 c_frame1point1 = winrt::float2(0.9f, 0.1f);
winrt::float2 c_frame1point2 = winrt::float2(1.0f, 0.2f);
winrt::float2 c_frame2point1 = winrt::float2(0.1f, 0.9f);
winrt::float2 c_frame2point2 = winrt::float2(0.2f, 1.0f);

void NavigationView::AnimateSelectionChangedToSelectedItem()
{
    // A selected child inside a collapsed parent shows its indicator on the parent.
    auto const container = FindLowestLevelContainerToDisplaySelectionIndicator();
    if (container && !container.IsSelected() && container.IsChildSelected())
    {
        AnimateSelectionChanged(container);
    }
    else
    {
        AnimateSelectionChanged(SelectedItem());
    }
}

// Please clear the field m_lastSelectedItemPendingAnimationInTopNav when calling this method to prevent garbage value and incorrect animation
// when the layout is invalidated as it's called in OnLayoutUpdated.
void NavigationView::AnimateSelectionChanged(const winrt::IInspectable& nextItem)
{
    // If we are delaying animation due to item movement in top nav overflow or
    // the template is not applied, dont do anything
    if (m_lastSelectedItemPendingAnimationInTopNav || !m_appliedTemplate)
    {
        return;
    }

    const auto generation = m_selectionChangeGeneration;
    winrt::UIElement prevIndicator = m_activeIndicator.get();
    winrt::UIElement nextIndicator = FindSelectionIndicator(nextItem);

    bool haveValidAnimation = false;
    // It's possible that AnimateSelectionChanged is called multiple times before the first animation is complete.
    // To have better user experience, if the selected target is the same, keep the first animation
    // If the selected target is not the same, abort the first animation and launch another animation.
    if (m_prevIndicator || m_nextIndicator) // There is ongoing animation
    {
        if (nextIndicator && m_nextIndicator.get() == nextIndicator) // animate to the same target, just wait for animation complete
        {
            haveValidAnimation = true;
        }
        else
        {
            // If the last animation is still playing, force it to complete.
            OnAnimationComplete(nullptr, nullptr);
            if (generation != m_selectionChangeGeneration)
            {
                return;
            }
        }
    }

    if (!haveValidAnimation)
    {
        winrt::UIElement paneContentGrid = m_paneContentGrid.get();

        if ((prevIndicator != nextIndicator) && paneContentGrid && prevIndicator && nextIndicator && SharedHelpers::IsAnimationsEnabled())
        {
            // An Opacity callback below can change the selection again. Record this transition first, so a newer one finds and
            // replaces it. A selection that shows the same indicator, or none yet, does not replace it and needs it to go on.
            m_prevIndicator.set(prevIndicator);
            m_nextIndicator.set(nextIndicator);
            m_activeIndicator.set(nextIndicator);
            const auto wasReplaced = [&]()
            {
                return m_prevIndicator.get() != prevIndicator || m_nextIndicator.get() != nextIndicator;
            };

            // Make sure both indicators are visible and in their original locations
            ResetElementAnimationProperties(prevIndicator, 1.0f);
            if (wasReplaced())
            {
                return;
            }
            ResetElementAnimationProperties(nextIndicator, 1.0f);
            if (wasReplaced())
            {
                return;
            }

            // get the item positions in the pane
            const winrt::Point point = winrt::Point(0, 0);
            float prevPos;
            float nextPos;

            const winrt::Point prevPosPoint = prevIndicator.TransformToVisual(paneContentGrid).TransformPoint(point);
            const winrt::Point nextPosPoint = nextIndicator.TransformToVisual(paneContentGrid).TransformPoint(point);
            const winrt::Size prevSize = prevIndicator.RenderSize();
            const winrt::Size nextSize = nextIndicator.RenderSize();

            bool areElementsAtSameDepth = false;
            if (IsTopNavigationView())
            {
                prevPos = prevPosPoint.X;
                nextPos = nextPosPoint.X;
                areElementsAtSameDepth = prevPosPoint.Y == nextPosPoint.Y;
            }
            else
            {
                prevPos = prevPosPoint.Y;
                nextPos = nextPosPoint.Y;
                areElementsAtSameDepth = prevPosPoint.X == nextPosPoint.X;
            }

            // Creating the batch must not request the NavigationView's non-strict handoff visual.
            winrt::CompositionScopedBatch scopedBatch = winrt::CompositionTarget::GetCompositorForCurrentThread().CreateScopedBatch(winrt::CompositionBatchTypes::Animation);

            if (!areElementsAtSameDepth)
            {
                const bool isNextBelow = prevPosPoint.Y < nextPosPoint.Y;
                prevIndicator.RenderSize().Height > prevIndicator.RenderSize().Width ?
                    PlayIndicatorNonSameLevelAnimations(prevIndicator, true, isNextBelow ? false : true) :
                    PlayIndicatorNonSameLevelTopPrimaryAnimation(prevIndicator, true);

                nextIndicator.RenderSize().Height > nextIndicator.RenderSize().Width ?
                    PlayIndicatorNonSameLevelAnimations(nextIndicator, false, isNextBelow ? true : false) :
                    PlayIndicatorNonSameLevelTopPrimaryAnimation(nextIndicator, false);
            }
            else
            {

                const float outgoingEndPosition = static_cast<float>(nextPos - prevPos);
                const float incomingStartPosition = static_cast<float>(prevPos - nextPos);

                // Play the animation on both the previous and next indicators
                PlayIndicatorAnimations(prevIndicator,
                    0,
                    outgoingEndPosition,
                    prevSize,
                    nextSize,
                    true);
                PlayIndicatorAnimations(nextIndicator,
                    incomingStartPosition,
                    0,
                    prevSize,
                    nextSize,
                    false);
            }

            scopedBatch.End();

            auto strongThis = get_strong();
            scopedBatch.Completed(
                [strongThis](auto sender, auto args)
                {
                    strongThis->OnAnimationComplete(sender, args);
                });
        }
        else if (prevIndicator != nextIndicator)
        {
            // if all else fails, or if animations are turned off, attempt to correctly set the positions and opacities of the indicators.
            // Update m_activeIndicator before mutating prevIndicator.Opacity so a reentrant selection change
            // observes the cleared indicator and its own m_activeIndicator is not overwritten on unwind.
            m_activeIndicator.set(nextIndicator);
            ResetElementAnimationProperties(prevIndicator, 0.0f, false /* forAnimation */);
            if (generation != m_selectionChangeGeneration)
            {
                return;
            }
            ResetElementAnimationProperties(nextIndicator, 1.0f, false /* forAnimation */);
        }
    }
}

void NavigationView::PlayIndicatorNonSameLevelAnimations(const winrt::UIElement& indicator, bool isOutgoing, bool fromTop)
{
    winrt::Visual visual = winrt::ElementCompositionPreview::GetElementVisual(indicator);
    winrt::Compositor comp = visual.Compositor();

    // Determine scaling of indicator (whether it is appearing or dissapearing)
    const float beginScale = isOutgoing ? 1.0f : 0.0f;
    const float endScale = isOutgoing ? 0.0f : 1.0f;
    const winrt::ScalarKeyFrameAnimation scaleAnim = comp.CreateScalarKeyFrameAnimation();
    scaleAnim.InsertKeyFrame(0.0f, beginScale);
    scaleAnim.InsertKeyFrame(1.0f, endScale);
    scaleAnim.Duration(600ms);

    // Determine where the indicator is animating from/to
    const winrt::Size size = indicator.RenderSize();
    const float dimension = IsTopNavigationView() ? size.Width : size.Height;
    const float newCenter = fromTop ? 0.0f : dimension;
    auto indicatorCenterPoint = visual.CenterPoint();
    indicatorCenterPoint.y = newCenter;
    visual.CenterPoint(indicatorCenterPoint);

    visual.StartAnimation(L"Scale.Y", scaleAnim);
}

void NavigationView::PlayIndicatorNonSameLevelTopPrimaryAnimation(const winrt::UIElement& indicator, bool isOutgoing)
{
    winrt::Visual visual = winrt::ElementCompositionPreview::GetElementVisual(indicator);
    winrt::Compositor comp = visual.Compositor();

    // Determine scaling of indicator (whether it is appearing or dissapearing)
    const float beginScale = isOutgoing ? 1.0f : 0.0f;
    const float endScale = isOutgoing ? 0.0f : 1.0f;
    const winrt::ScalarKeyFrameAnimation scaleAnim = comp.CreateScalarKeyFrameAnimation();
    scaleAnim.InsertKeyFrame(0.0f, beginScale);
    scaleAnim.InsertKeyFrame(1.0f, endScale);
    scaleAnim.Duration(600ms);

    // Determine where the indicator is animating from/to
    const winrt::Size size = indicator.RenderSize();
    const float newCenter = size.Width /2;
    auto indicatorCenterPoint = visual.CenterPoint();
    indicatorCenterPoint.y = newCenter;
    visual.CenterPoint(indicatorCenterPoint);

    visual.StartAnimation(L"Scale.X", scaleAnim);
}

void NavigationView::PlayIndicatorAnimations(const winrt::UIElement& indicator, float from, float to, winrt::Size beginSize, winrt::Size endSize, bool isOutgoing)
{
    const winrt::Visual visual = winrt::ElementCompositionPreview::GetElementVisual(indicator);
    const winrt::Compositor comp = visual.Compositor();

    const winrt::Size size = indicator.RenderSize();
    const float dimension = IsTopNavigationView() ? size.Width : size.Height;

    float beginScale = 1.0f;
    float endScale = 1.0f;
    if (IsTopNavigationView() && fabs(size.Width) > 0.001f)
    {
        beginScale = beginSize.Width / size.Width;
        endScale = endSize.Width / size.Width;
    }

    winrt::StepEasingFunction singleStep = comp.CreateStepEasingFunction();
    singleStep.IsFinalStepSingleFrame(true);

    if (isOutgoing)
    {
        // fade the outgoing indicator so it looks nice when animating over the scroll area
        winrt::ScalarKeyFrameAnimation opacityAnim = comp.CreateScalarKeyFrameAnimation();
        opacityAnim.InsertKeyFrame(0.0f, 1.0);
        opacityAnim.InsertKeyFrame(0.333f, 1.0, singleStep);
        opacityAnim.InsertKeyFrame(1.0f, 0.0, comp.CreateCubicBezierEasingFunction(c_frame2point1, c_frame2point2));
        opacityAnim.Duration(600ms);

        visual.StartAnimation(L"Opacity", opacityAnim);
    }

    winrt::ScalarKeyFrameAnimation posAnim = comp.CreateScalarKeyFrameAnimation();
    posAnim.InsertKeyFrame(0.0f, from < to ? from : (from + (dimension * (beginScale - 1))));
    posAnim.InsertKeyFrame(0.333f, from < to ? (to + (dimension * (endScale - 1))) : to, singleStep);
    posAnim.Duration(600ms);

    winrt::ScalarKeyFrameAnimation scaleAnim = comp.CreateScalarKeyFrameAnimation();
    scaleAnim.InsertKeyFrame(0.0f, beginScale);
    scaleAnim.InsertKeyFrame(0.333f, abs(to - from) / dimension + (from < to ? endScale : beginScale), comp.CreateCubicBezierEasingFunction(c_frame1point1, c_frame1point2));
    scaleAnim.InsertKeyFrame(1.0f, endScale, comp.CreateCubicBezierEasingFunction(c_frame2point1, c_frame2point2));
    scaleAnim.Duration(600ms);

    winrt::ScalarKeyFrameAnimation centerAnim = comp.CreateScalarKeyFrameAnimation();
    centerAnim.InsertKeyFrame(0.0f, from < to ? 0.0f : dimension);
    centerAnim.InsertKeyFrame(1.0f, from < to ? dimension : 0.0f, singleStep);
    centerAnim.Duration(200ms);

    if (IsTopNavigationView())
    {
        visual.StartAnimation(L"Offset.X", posAnim);
        visual.StartAnimation(L"Scale.X", scaleAnim);
        visual.StartAnimation(L"CenterPoint.X", centerAnim);
    }
    else
    {
        visual.StartAnimation(L"Offset.Y", posAnim);
        visual.StartAnimation(L"Scale.Y", scaleAnim);
        visual.StartAnimation(L"CenterPoint.Y", centerAnim);
    }
}

void NavigationView::OnAnimationComplete(const winrt::IInspectable& /*sender*/, const winrt::CompositionBatchCompletedEventArgs& /*args*/)
{
    // An Opacity callback can start another selection. Clear this transition first, so it cannot clear that one's.
    const auto prevIndicator = m_prevIndicator.get();
    const auto nextIndicator = m_nextIndicator.get();
    m_prevIndicator.set(nullptr);
    m_nextIndicator.set(nullptr);

    ResetElementAnimationProperties(prevIndicator, 0.0f);
    if (nextIndicator == m_activeIndicator.get())
    {
        ResetElementAnimationProperties(nextIndicator, 1.0f);
    }
}

winrt::DependencyProperty NavigationView::GetAnimatedSelectionIndicatorProperty()
{
    static GlobalDependencyProperty s_AnimatedSelectionIndicatorProperty =
        InitializeDependencyProperty(
            L"AnimatedSelectionIndicator",
            winrt::name_of<bool>(),
            winrt::name_of<winrt::NavigationView>(),
            true /* isAttached */,
            winrt::box_value(false));

    return s_AnimatedSelectionIndicatorProperty;
}

void NavigationView::ResetElementAnimationProperties(const winrt::UIElement& element, float desiredOpacity, bool forAnimation)
{
    if (element)
    {
        const auto animatedIndicatorProperty = GetAnimatedSelectionIndicatorProperty();
        const bool wasAnimated = winrt::unbox_value<bool>(element.GetValue(animatedIndicatorProperty));
        if (forAnimation || wasAnimated)
        {
            const auto visual = winrt::ElementCompositionPreview::GetElementVisual(element);
            if (!wasAnimated)
            {
                element.SetValue(animatedIndicatorProperty, winrt::box_value(true));
            }
            visual.Offset(winrt::float3(0.0f, 0.0f, 0.0f));
            visual.Scale(winrt::float3(1.0f, 1.0f, 1.0f));
            visual.Opacity(desiredOpacity);
        }

        // Last, because its callbacks can start another selection, which then owns the visual.
        element.Opacity(desiredOpacity);
    }
}

winrt::NavigationViewItemBase NavigationView::NavigationViewItemBaseOrSettingsContentFromData(const winrt::IInspectable& data)
{
    return GetContainerForData<winrt::NavigationViewItemBase>(data);
}

winrt::NavigationViewItem NavigationView::NavigationViewItemOrSettingsContentFromData(const winrt::IInspectable& data)
{
    return GetContainerForData<winrt::NavigationViewItem>(data);
}

winrt::UIElement NavigationView::FindSelectionIndicator(const winrt::IInspectable& item)
{
    if (item)
    {
        if (auto const container = NavigationViewItemOrSettingsContentFromData(item))
        {
            if (const auto indicator = winrt::get_self<NavigationViewItem>(container)->GetSelectionIndicator())
            {
                return indicator;
            }
            else
            {
                // Indicator was not found, so maybe the layout hasn't updated yet.
                // So let's do that now.
                container.UpdateLayout();
                // Before manually calling ApplyTemplate, make sure the NavigationViewItem is aware
                // of its owning NavigationView (it is required info for the NavigationViewItem ApplyTemplate process).
                winrt::get_self<NavigationViewItem>(container)->SetNavigationViewParent(*this);
                container.ApplyTemplate();
                return winrt::get_self<NavigationViewItem>(container)->GetSelectionIndicator();
            }
        }
    }
    return nullptr;
}

void NavigationView::RaiseSelectionChangedEvent(winrt::IInspectable const& nextItem, bool isSettingsItem, NavigationRecommendedTransitionDirection recommendedDirection)
{
    auto eventArgs = winrt::make_self<NavigationViewSelectionChangedEventArgs>();
    eventArgs->SelectedItem(nextItem);
    eventArgs->IsSettingsSelected(isSettingsItem);
    if (nextItem)
    {
        if (auto container = NavigationViewItemBaseOrSettingsContentFromData(nextItem))
        {
            eventArgs->SelectedItemContainer(container);
        }
        else if (container = GetContainerForIndexPath(m_selectionModel.SelectedIndex(), false /* lastVisible */, true /* forceRealize */))
        {
            // A deferred notification (CompletePendingSelectionChange) can run after the item's containers were torn down
            // (the NavigationView was unloaded), or force-realize a child inside a closed top-nav flyout repeater whose
            // visual parent is inactive; only report a container that still presents nextItem.
            MUX_ASSERT(!IsLoaded() || !winrt::VisualTreeHelper::GetParent(container) || MenuItemFromContainer(container) == nextItem);
            if (MenuItemFromContainer(container) == nextItem)
            {
                eventArgs->SelectedItemContainer(container);
            }
        }
    }
    eventArgs->RecommendedNavigationTransitionInfo(CreateNavigationTransitionInfo(recommendedDirection));
    m_selectionChangedEventSource(*this, *eventArgs);
}

// SelectsOnInvoked gates selection in the invocation path, not explicit SelectedItem or IsSelected changes.
void NavigationView::ChangeSelection(const winrt::IInspectable& prevItem, const winrt::IInspectable& nextItem)
{
    const auto pendingPreviousItem = std::exchange(m_itemPendingUnselection, std::nullopt);
    const auto generation = ++m_selectionChangeGeneration;
    const bool isSettingsItem = IsSettingsItem(nextItem);
    NavigationViewTip::SelectionRun tipRun{ *this, PaneDisplayMode(), IsTopNavigationView(), isSettingsItem };

    // Other transition other than default only apply to topnav
    // when clicking overflow on topnav, transition is from bottom
    // otherwise if prevItem is on left side of nextActualItem, transition is from left
    //           if prevItem is on right side of nextActualItem, transition is from right
    // click on Settings item is considered Default
    auto recommendedDirection = [this, prevItem, nextItem]()
    {
        if (IsTopNavigationView())
        {
            if (m_selectionChangeFromOverflowMenu)
            {
                return NavigationRecommendedTransitionDirection::FromOverflow;
            }
            else if (prevItem && nextItem)
            {
                return GetRecommendedTransitionDirection(NavigationViewItemBaseOrSettingsContentFromData(prevItem),
                    NavigationViewItemBaseOrSettingsContentFromData(nextItem));
            }
        }
        return NavigationRecommendedTransitionDirection::Default;
    }();

    // Bug 17850504, Customer may use NavigationViewItem.IsSelected in ItemInvoke or SelectionChanged Event.
    // To keep the logic the same as RS4, ItemInvoke is before unselect the old item
    // And SelectionChanged is after we selected the new item.
    const auto selectedItem = SelectedItem();
    if (m_shouldRaiseItemInvokedAfterSelection)
    {
        m_itemPendingUnselection = pendingPreviousItem.value_or(prevItem);
        auto scopeGuard = gsl::finally([this]()
        {
            m_itemPendingUnselection.reset();
        });
        m_shouldRaiseItemInvokedAfterSelection = false;
        RaiseItemInvoked(nextItem, isSettingsItem, NavigationViewItemOrSettingsContentFromData(nextItem), recommendedDirection);

        // A reentrant selection owns the remaining work, even if it returns to the invoked item.
        if (!m_itemPendingUnselection)
        {
            return;
        }
    }

    if (pendingPreviousItem && *pendingPreviousItem && *pendingPreviousItem != nextItem)
    {
        // The selection model has already moved to the invoked item, so this deselection cannot change it.
        // Don't suppress the model callback: a selection made from this item's IsSelected callback must take ownership.
        ChangeSelectStatusForItem(*pendingPreviousItem, false /*selected*/);
    }
    // Each step below can run app callbacks (IsSelected / IsChildSelected) that start a reentrant selection.
    // Any reentrant ChangeSelection has completed the selection, even if it returned to nextItem.
    const auto selectionOwnershipLost = [this, generation, &selectedItem]()
    {
        return generation != m_selectionChangeGeneration || selectedItem != SelectedItem();
    };
    if (selectionOwnershipLost())
    {
        return;
    }
    UnselectPrevItem(prevItem, nextItem);
    if (selectionOwnershipLost())
    {
        return;
    }
    ChangeSelectStatusForItem(nextItem, true /*selected*/);
    if (selectionOwnershipLost())
    {
        return;
    }
    const bool isNextItemInMenus = UpdateSelectionModelSelectionForSelectedItem(nextItem);
    if (selectionOwnershipLost())
    {
        return;
    }

    // nextItem has no index path when it is null or an item outside the menus (#8266), so any path left in the
    // selection model is stale (unless the model already holds nextItem, e.g. while its container is detached).
    bool hasStaleSelectionModelPath = m_selectionModel && (!nextItem || (m_appliedTemplate && !isNextItemInMenus));
    if (hasStaleSelectionModelPath && nextItem)
    {
        // Reading the model's item calls into the items source (GetAt/IndexOf), which can start a new selection.
        hasStaleSelectionModelPath = !winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(nextItem);
        if (selectionOwnershipLost())
        {
            return;
        }
    }

    if (hasStaleSelectionModelPath)
    {
        // Nothing is left to move out of the Top overflow when its flyout closes.
        m_moveTopNavOverflowItemOnFlyoutClose = false;

        // A redirect can clear SelectedItem before the invoked item's container was selected, and a data item
        // selected before its container existed never had a container to deselect, so no container deselection
        // removes the old item from the selection model.
        if (auto const selectedIndexPath = m_selectionModel.SelectedIndex())
        {
            auto scopeGuard = gsl::finally([this, setIgnoreNextSelectionChangeToFalse = !m_shouldIgnoreNextSelectionChange]()
            {
                if (setIgnoreNextSelectionChangeToFalse)
                {
                    m_shouldIgnoreNextSelectionChange = false;
                }
            });
            m_shouldIgnoreNextSelectionChange = true;
            UpdateIsChildSelected(selectedIndexPath, nullptr);
            if (selectionOwnershipLost())
            {
                return;
            }
            m_selectionModel.ClearSelection();
            // A deferred move of an overflow item (see OnFlyoutClosing) would act on the path that was just dropped.
            m_moveTopNavOverflowItemOnFlyoutClose = false;
        }
    }

    {
        auto scopeGuard = gsl::finally([this]()
        {
            m_shouldIgnoreUIASelectionRaiseAsExpandCollapseWillRaise = false;
        });

        // Selection changed and we need to notify UIA
        // HOWEVER expand collapse can also trigger if an item can expand/collapse
        // There are multiple cases when selection changes:
        // - Through click on item with no children -> No expand/collapse change
        // - Through click on item with children -> Expand/collapse change
        // - Through API with item without children -> No expand/collapse change
        // - Through API with item with children -> No expand/collapse change
        if (!m_shouldIgnoreUIASelectionRaiseAsExpandCollapseWillRaise)
        {
            if (winrt::AutomationPeer peer = winrt::FrameworkElementAutomationPeer::FromElement(*this))
            {
                auto navViewItemPeer = peer.as<winrt::NavigationViewAutomationPeer>();
                winrt::get_self<NavigationViewAutomationPeer>(navViewItemPeer)->RaiseSelectionChangedEvent(
                    prevItem, nextItem
                );
            }
        }
    }

    // If this item has an associated container, we'll raise the SelectionChanged event on it immediately.
    if (auto const nvi = NavigationViewItemOrSettingsContentFromData(nextItem))
    {
        // This selection supersedes a notification still waiting for an earlier item's container;
        // otherwise that stale SelectionChanged would be raised after this one.
        m_isSelectionChangedPending = false;
        m_pendingSelectionChangedItem = nullptr;
        m_pendingSelectionChangedDirection = NavigationRecommendedTransitionDirection::Default;
        m_selectedItemLayoutUpdatedRevoker.revoke();

        // An unrealized descendant shows the indicator on its lowest visible ancestor.
        auto const selectedIndex = m_selectionModel.SelectedIndex();
        const bool isUnrealizedDescendant = !winrt::VisualTreeHelper::GetParent(nvi) && selectedIndex && selectedIndex.GetSize() > 2 && m_selectionModel.SelectedItem() == nextItem;
        AnimateSelectionChanged(isUnrealizedDescendant ? FindLowestLevelContainerToDisplaySelectionIndicator() : nvi);
        RaiseSelectionChangedEvent(nextItem, isSettingsItem, recommendedDirection);
        ClosePaneIfNeccessaryAfterItemIsClicked(nvi);
    }
    else
    {
        if (!nextItem)
        {
            // Clearing selection has no container to wait for; reset the active indicator immediately
            // so a subsequent selection change cannot animate from a stale indicator.
            m_lastSelectedItemPendingAnimationInTopNav.set(nullptr);
            m_selectedItemLayoutUpdatedRevoker.revoke();
            AnimateSelectionChanged(nullptr);
            if (selectionOwnershipLost())
            {
                return;
            }
        }

        // For an unrealized item, wait until a container gets realized and fall back at Low priority.
        // Clearing selection has no container to realize, so dispatch SelectionChanged at Normal priority
        // so it is not starved behind Normal-priority work while still avoiding synchronous re-entrancy
        // during collection or items-source updates.
        m_isSelectionChangedPending = true;
        m_pendingSelectionChangedItem = nextItem;
        m_pendingSelectionChangedDirection = recommendedDirection;

        // Previously we used get_weak() here, but we hit a refcounting problem where
        // in some scenarios the outer object gets an extra Release() in this process.
        auto weakThis {winrt::make_weak(static_cast<winrt::NavigationView>(*this))};
        DispatcherQueue().TryEnqueue(
            nextItem ? winrt::DispatcherQueuePriority::Low : winrt::DispatcherQueuePriority::Normal,
            winrt::DispatcherQueueHandler([weakThis, generation]()
            {
                if (auto strongThis = weakThis.get())
                {
                    NavigationView* rawThis = winrt::get_self<NavigationView>(strongThis);
                    if (rawThis->m_selectionChangeGeneration == generation)
                    {
                        rawThis->CompletePendingSelectionChange();
                    }
                }
            }));
    }

    if (tipRun.IsActive())
    {
        if (generation != m_selectionChangeGeneration)
        {
            tipRun.Ignore(NavigationViewTip::SelectionTipReason::superseded);
        }
        else if (!m_appliedTemplate)
        {
            tipRun.Ignore(NavigationViewTip::SelectionTipReason::not_ready);
        }
        else
        {
            const auto result = CheckSelectionForTip(prevItem, nextItem);
            // The check looks up containers through the app's items source (e.g. IndexOf), which can select another item.
            if (generation != m_selectionChangeGeneration)
            {
                tipRun.Ignore(NavigationViewTip::SelectionTipReason::superseded);
            }
            else
            {
                tipRun.Complete(result);
            }
        }
    }
}

// Read-only checks for NavigationViewSelectionTest. Containers that are unrealized or no longer in this NavigationView's menus
// (e.g. removed by an app handler) are skipped: there is nothing on screen for this control to disagree with.
NavigationViewTip::SelectionTipReason NavigationView::CheckSelectionForTip(const winrt::IInspectable& prevItem, const winrt::IInspectable& nextItem)
{
    using Reason = NavigationViewTip::SelectionTipReason;
    try
    {
        if (SelectedItem() != nextItem)
        {
            return Reason::selected_item_mismatch;
        }

        auto const ownedContainerFromData = [this](const winrt::IInspectable& item) -> winrt::NavigationViewItem
        {
            if (auto const container = NavigationViewItemOrSettingsContentFromData(item))
            {
                // A container with no visual parent is not on screen (for example, a child of a collapsed
                // parent, or a hidden Settings item), so it is not judged. ChangeSelection treats it the same
                // way (isUnrealizedDescendant). Settings gets the same owner and menu checks as any other item,
                // because an app can move a hidden Settings item into another NavigationView.
                if (!winrt::VisualTreeHelper::GetParent(container))
                {
                    return nullptr;
                }
                auto const containerImpl = winrt::get_self<NavigationViewItem>(container);
                auto const owner = containerImpl->GetNavigationView();
                if (owner && winrt::get_self<NavigationView>(owner) == this && containerImpl->IsInNavigationViewMenu())
                {
                    return container;
                }
            }
            return nullptr;
        };

        auto const nextContainer = ownedContainerFromData(nextItem);
        if (nextContainer && !nextContainer.IsSelected())
        {
            return Reason::selected_container_not_selected;
        }

        if (prevItem && prevItem != nextItem)
        {
            if (auto const prevContainer = ownedContainerFromData(prevItem))
            {
                if (prevContainer != nextContainer && prevContainer.IsSelected())
                {
                    return Reason::previous_container_still_selected;
                }
            }
        }
        return Reason::scenario_completed;
    }
    catch (...)
    {
        return Reason::unwound_by_exception;
    }
}



void NavigationView::CompletePendingSelectionChange()
{
    // Used both for the Low-priority fallback when an unrealized item's container is never
    // realized (e.g. in a collapsed repeater) and for Normal-priority SelectionChanged(null)
    // dispatch when clearing selection.
    if (m_isSelectionChangedPending)
    {
        AnimateSelectionChanged(FindLowestLevelContainerToDisplaySelectionIndicator());

        m_isSelectionChangedPending = false;

        auto item = m_pendingSelectionChangedItem;
        auto direction = m_pendingSelectionChangedDirection;

        m_pendingSelectionChangedItem = nullptr;
        m_pendingSelectionChangedDirection = NavigationRecommendedTransitionDirection::Default;

        RaiseSelectionChangedEvent(item, IsSettingsItem(item), direction);
    }
}

// Returns whether selectedItem was found in the menus.
bool NavigationView::UpdateSelectionModelSelectionForSelectedItem(const winrt::IInspectable& selectedItem)
{
    if (!m_appliedTemplate)
    {
        return false;
    }

    const auto generation = m_selectionChangeGeneration;
    winrt::IndexPath indexPath{ nullptr };

    if (auto container = NavigationViewItemBaseOrSettingsContentFromData(selectedItem))
    {
        indexPath = GetIndexPathForContainer(container);
    }
    else
    {
        indexPath = GetIndexPathOfItem(selectedItem);
    }

    if (m_selectionChangeGeneration != generation || SelectedItem() != selectedItem)
    {
        return false;
    }

    if (indexPath && indexPath.GetSize() > 0)
    {
        // The SelectedItem property has already been updated. So we want to block any logic from executing
        // in the SelectionModel selection changed callback.
        auto scopeGuard = gsl::finally([this]()
            {
                m_shouldIgnoreNextSelectionChange = false;
            });
        m_shouldIgnoreNextSelectionChange = true;
        UpdateSelectionModelSelection(indexPath);
        return true;
    }
    return false;
}

void NavigationView::UpdateSelectionModelSelection(const winrt::IndexPath& ip)
{
    auto const prevIndexPath = m_selectionModel.SelectedIndex();
    m_selectionModel.SelectAt(ip);
    // SelectAt raises SelectionChanged synchronously, and handlers there can change the selection or remove the item.
    UpdateIsChildSelected(prevIndexPath, m_selectionModel.SelectedIndex());
}

void NavigationView::UpdateIsChildSelected(const winrt::IndexPath& prevIP, const winrt::IndexPath& nextIP)
{
    // IsChildSelected is public, so its callbacks can start a new selection, which updates the parent chain itself.
    const auto generation = m_selectionChangeGeneration;
    if (prevIP && prevIP.GetSize() > 0)
    {
        UpdateIsChildSelectedForIndexPath(prevIP, false /*isChildSelected*/);
    }

    if (generation == m_selectionChangeGeneration && nextIP && nextIP.GetSize() > 0)
    {
        UpdateIsChildSelectedForIndexPath(nextIP, true /*isChildSelected*/);
    }
}

NavigationView::PreparedContainerSelectionState NavigationView::ComputePreparedContainerSelectionState(
    const winrt::NavigationViewItem& nvi,
    const winrt::ItemsRepeater& ir,
    int preparedIndex,
    bool checkSelectedItem)
{
    PreparedContainerSelectionState state{};
    const auto generation = m_selectionChangeGeneration;

    // Resolve the container's index path BEFORE snapshotting m_selectionModel/SelectedItem so
    // any app callback triggered during path resolution cannot leave us comparing a stale snapshot.
    // For Top primary/overflow repeaters, map preparedIndex directly to the original source index
    // instead of round-tripping through IndexOf(item) (which collides on duplicate item references).
    winrt::IndexPath ip{ nullptr };
    if (ir && ir == m_topNavRepeater.get())
    {
        const int originalIndex = m_topDataProvider.ConvertIndexToOriginalIndex(preparedIndex, NavigationViewSplitVectorID::PrimaryList);
        if (originalIndex != s_itemNotFound)
        {
            ip = IndexPath::CreateFromIndices(std::vector<int>{ c_mainMenuBlockIndex, originalIndex });
        }
    }
    else if (ir && ir == m_topNavRepeaterOverflowView.get())
    {
        const int originalIndex = m_topDataProvider.ConvertIndexToOriginalIndex(preparedIndex, NavigationViewSplitVectorID::OverflowList);
        if (originalIndex != s_itemNotFound)
        {
            ip = IndexPath::CreateFromIndices(std::vector<int>{ c_mainMenuBlockIndex, originalIndex });
        }
    }
    else
    {
        ip = GetIndexPathForContainer(nvi);
    }

    auto const selectedIndex = m_selectionModel.SelectedIndex();
    auto const selectedItem = SelectedItem();
    // Use value-aware SelectionModel::IsSelectedItem so boxed value types (e.g. List<int>) match reliably.
    if (ip && ip.GetSize() >= 2 &&
        selectedItem && selectedIndex && selectedIndex.GetSize() >= 2 &&
        (!checkSelectedItem || winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(selectedItem)))
    {
        if (ip.CompareTo(selectedIndex) == 0)
        {
            state.isSelected = true;
        }
        else if (ip.GetSize() < selectedIndex.GetSize())
        {
            state.isChildSelected = true;
            for (int i = 0; i < ip.GetSize(); i++)
            {
                if (ip.GetAt(i) != selectedIndex.GetAt(i))
                {
                    state.isChildSelected = false;
                    break;
                }
            }
        }
    }

    if (generation != m_selectionChangeGeneration && checkSelectedItem)
    {
        // A source callback (e.g. GetAt/IndexOf) redirected selection mid-query, so discard this result. The redirect has
        // already updated the selection model, so recompute without asking the source, which could redirect again.
        return ComputePreparedContainerSelectionState(nvi, ir, preparedIndex, false /*checkSelectedItem*/);
    }

    return state;
}

// Updates IsSelected of a container whose template uses x:Phase, unless a binding sets it in one of the phases. Doing that before the
// last phase is not safe: a two-way {x:Bind} would write the value to the item before the item's own value is read.
void NavigationView::SyncIsSelectedAfterPhasing(const winrt::NavigationViewItem& nvi)
{
    // Not get_weak(), see the constructor.
    auto weakThis {winrt::make_weak(static_cast<winrt::NavigationView>(*this))};
    // The phase is the priority, so this runs after the phases of all containers.
    BuildTreeScheduler::RegisterWork(std::numeric_limits<int>::max(), [weakThis, weakContainer = winrt::make_weak(nvi)]()
        {
            auto const strongThis = weakThis.get();
            auto const container = weakContainer.get();
            if (!strongThis || !container)
            {
                return;
            }

            auto const rawThis = winrt::get_self<NavigationView>(strongThis);
            auto const repeater = rawThis->GetParentItemsRepeaterForContainer(container);
            const int index = repeater ? repeater.GetElementIndex(container) : -1;
            if (index < 0 || !rawThis->IsContainerInMenuItemsTree(container))
            {
                return;
            }

            const bool isSelected = rawThis->ComputePreparedContainerSelectionState(container, repeater, index).isSelected;

            // Since this was queued, IsSelected can have been set or bound. The container can also have been reused by another
            // NavigationView with the same template, because the recycle pool belongs to the template.
            auto const containerImpl = winrt::get_self<NavigationViewItem>(container);
            if (container.IsSelected() != isSelected && !containerImpl->IsSelectedSetForCurrentItem() &&
                containerImpl->GetNavigationView() == strongThis)
            {
                container.IsSelected(isSelected);
                // The selection indicator may have been placed based on the old value.
                rawThis->AnimateSelectionChangedToSelectedItem();
            }
        });
}

void NavigationView::UpdateIsChildSelectedForIndexPath(const winrt::IndexPath& ip, bool isChildSelected)
{
    const auto generation = m_selectionChangeGeneration;
    // Update the isChildSelected property for every container on the IndexPath (with the exception of the actual container pointed to by the indexpath)
    auto container = GetContainerForIndex(ip.GetAt(1), ip.GetAt(0) == c_footerMenuBlockIndex /*inFooter*/);
    if (!container)
    {
        if (auto const source = m_selectionModelSource.GetAt(ip.GetAt(0)))
        {
            auto const items = winrt::ItemsSourceView(source);
            if (ip.GetAt(1) < items.Count())
            {
                container = items.GetAt(ip.GetAt(1)).try_as<winrt::UIElement>();
            }
        }
    }
    // first index is fo mainmenu or footer
    // second is index of item in mainmenu or footer
    // next in menuitem children
    auto index = 2;
    bool reconcileWithCurrentSelection = false;
    // IsChildSelected is public, so an app callback can select another container (e.g. C.IsSelected = true). That selection
    // reaches NavigationView only through the SelectionModel, so don't let a suppression set by an outer internal update
    // (UnselectPrevItem, UpdateSelectionModelSelectionForSelectedItem, ...) drop it: it must take ownership of the selection.
    const auto setIsChildSelected = [this](const winrt::NavigationViewItem& nvi, bool value)
    {
        auto scopeGuard = gsl::finally([this, ignoreNextSelectionChange = m_shouldIgnoreNextSelectionChange]()
        {
            m_shouldIgnoreNextSelectionChange = ignoreNextSelectionChange;
        });
        m_shouldIgnoreNextSelectionChange = false;
        nvi.IsChildSelected(value);
    };
    while (container)
    {
        if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
        {
            if (reconcileWithCurrentSelection)
            {
                // The container at this level owns the first `index` entries of ip. It has a selected child
                // only if the current selection lies beneath it.
                bool hasSelectedChild = false;
                if (auto const selectedIndex = m_selectionModel.SelectedIndex())
                {
                    if (selectedIndex.GetSize() > index)
                    {
                        hasSelectedChild = true;
                        for (int i = 0; i < index && hasSelectedChild; i++)
                        {
                            hasSelectedChild = selectedIndex.GetAt(i) == ip.GetAt(i);
                        }
                    }
                }
                setIsChildSelected(nvi, hasSelectedChild);
            }
            else
            {
                setIsChildSelected(nvi, isChildSelected);
                if (generation != m_selectionChangeGeneration)
                {
                    // A callback started a new selection. Don't abandon the rest of this chain: the new selection
                    // only updated its own previous and next paths, so bring the remaining levels in line with it.
                    reconcileWithCurrentSelection = true;
                }
            }
            if (index < ip.GetSize() - 1)
            {
                container = nullptr;
                if (auto const nextIR = winrt::get_self<NavigationViewItem>(nvi)->GetRepeater())
                {
                    container = nextIR.TryGetElement(ip.GetAt(index));
                }
                if (!container)
                {
                    if (auto const children = GetChildren(nvi))
                    {
                        auto items = children.try_as<winrt::ItemsSourceView>();
                        if (!items)
                        {
                            items = winrt::ItemsSourceView(children);
                        }
                        if (ip.GetAt(index) < items.Count())
                        {
                            container = items.GetAt(ip.GetAt(index)).try_as<winrt::UIElement>();
                        }
                    }
                }
                index++;
                continue;
            }
        }
        container = nullptr;
    }
}

void NavigationView::RaiseItemInvoked(winrt::IInspectable const& item,
    bool isSettings,
    winrt::NavigationViewItemBase const& container,
    NavigationRecommendedTransitionDirection recommendedDirection)
{
    auto invokedItem = item;
    auto invokedContainer = container;

    auto eventArgs = winrt::make_self<NavigationViewItemInvokedEventArgs>();

    if (container)
    {
        invokedItem = container.Content();
    }
    else
    {
        // InvokedItem is container for Settings, but Content of item for other ListViewItem
        if (!isSettings)
        {
            if (auto containerFromData = NavigationViewItemBaseOrSettingsContentFromData(item))
            {
                invokedItem = containerFromData.Content();
                invokedContainer = containerFromData;
            }
        }
        else
        {
            MUX_ASSERT(item);
            invokedContainer = item.try_as<winrt::NavigationViewItemBase>();
            MUX_ASSERT(invokedContainer);
        }
    }
    eventArgs->InvokedItem(invokedItem);
    eventArgs->InvokedItemContainer(invokedContainer);
    eventArgs->IsSettingsInvoked(isSettings);
    eventArgs->RecommendedNavigationTransitionInfo(CreateNavigationTransitionInfo(recommendedDirection));
    m_itemInvokedEventSource(*this, *eventArgs);
}

// forceSetDisplayMode: On first call to SetDisplayMode, force setting to initial values
void NavigationView::SetDisplayMode(const winrt::NavigationViewDisplayMode& displayMode, bool forceSetDisplayMode)
{
    // Need to keep the VisualStateGroup "DisplayModeGroup" updated even if the actual
    // display mode is not changed. This is due to the fact that there can be a transition between
    // 'Minimal' and 'MinimalWithBackButton'.
    UpdateVisualStateForDisplayModeGroup(displayMode);

    if (forceSetDisplayMode || DisplayMode() != displayMode)
    {
        // Update header visibility based on what the new display mode will be
        UpdateHeaderVisibility(displayMode);

        UpdatePaneTabFocusNavigation();

        UpdatePaneToggleSize();

        RaiseDisplayModeChanged(displayMode);
    }
}

// To support TopNavigationView, DisplayModeGroup in visualstate(We call it VisualStateDisplayMode) is decoupled with DisplayMode.
// The VisualStateDisplayMode is the combination of TopNavigationView, DisplayMode, PaneDisplayMode.
// Here is the mapping:
//    TopNav -> Minimal
//    PaneDisplayMode::Left || (PaneDisplayMode::Auto && DisplayMode::Expanded) -> Expanded
//    PaneDisplayMode::LeftCompact || (PaneDisplayMode::Auto && DisplayMode::Compact) -> Compact
//    Map others to Minimal or MinimalWithBackButton
NavigationViewVisualStateDisplayMode NavigationView::GetVisualStateDisplayMode(const winrt::NavigationViewDisplayMode& displayMode)
{
    const auto paneDisplayMode = PaneDisplayMode();

    if (IsTopNavigationView())
    {
        return NavigationViewVisualStateDisplayMode::Minimal;
    }

    if (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::Left ||
        (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::Auto && displayMode == winrt::NavigationViewDisplayMode::Expanded))
    {
        return NavigationViewVisualStateDisplayMode::Expanded;
    }

    if (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::LeftCompact ||
        (paneDisplayMode == winrt::NavigationViewPaneDisplayMode::Auto && displayMode == winrt::NavigationViewDisplayMode::Compact))
    {
        return NavigationViewVisualStateDisplayMode::Compact;
    }

    // In minimal mode, when the NavView is closed, the HeaderContent doesn't have
    // its own dedicated space, and must 'share' the top of the NavView with the
    // pane toggle button ('hamburger' button) and the back button.
    // When the NavView is open, the close button is taking space instead of the back button.
    if (ShouldShowBackButton() || ShouldShowCloseButton())
    {
        return NavigationViewVisualStateDisplayMode::MinimalWithBackButton;
    }
    else
    {
        return NavigationViewVisualStateDisplayMode::Minimal;
    }
}

void NavigationView::UpdateVisualStateForDisplayModeGroup(const winrt::NavigationViewDisplayMode& displayMode)
{
    if (auto splitView = m_rootSplitView.get())
    {
        const auto visualStateDisplayMode = GetVisualStateDisplayMode(displayMode);
        auto visualStateName = L"";
        auto splitViewDisplayMode = winrt::SplitViewDisplayMode::Overlay;
        const auto visualStateNameMinimal = L"Minimal";

        switch (visualStateDisplayMode)
        {
        case NavigationViewVisualStateDisplayMode::MinimalWithBackButton:
            visualStateName = L"MinimalWithBackButton";
            splitViewDisplayMode = winrt::SplitViewDisplayMode::Overlay;
            break;
        case NavigationViewVisualStateDisplayMode::Minimal:
            visualStateName = visualStateNameMinimal;
            splitViewDisplayMode = winrt::SplitViewDisplayMode::Overlay;
            break;
        case NavigationViewVisualStateDisplayMode::Compact:
            visualStateName = L"Compact";
            splitViewDisplayMode = winrt::SplitViewDisplayMode::CompactOverlay;
            break;
        case NavigationViewVisualStateDisplayMode::Expanded:
            visualStateName = L"Expanded";
            splitViewDisplayMode = winrt::SplitViewDisplayMode::CompactInline;
            break;
        }

        // When the pane is made invisible we need to collapse the pane part of the SplitView
        if (!IsPaneVisible())
        {
            splitViewDisplayMode = winrt::SplitViewDisplayMode::CompactOverlay;
        }

        auto handled = false;
        if (visualStateName == visualStateNameMinimal && IsTopNavigationView())
        {
            // TopNavigationMinimal was introduced in 19H1. We need to fallback to Minimal if the customer uses an older template.
            handled = winrt::VisualStateManager::GoToState(*this, L"TopNavigationMinimal", false /*useTransitions*/);
        }
        if (!handled)
        {
            winrt::VisualStateManager::GoToState(*this, visualStateName, false /*useTransitions*/);
        }

        // Updating the splitview 'DisplayMode' property in some diplaymodes causes children to be added to the popup root.
        // This causes an exception if the NavigationView is in the popup root itself (as SplitView is trying to add children to the tree while it is being measured).
        // Due to this, we want to defer updating this property for all calls coming from `OnApplyTemplate`to the OnLoaded function.
        if (m_fromOnApplyTemplate)
        {
            m_updateVisualStateForDisplayModeFromOnLoaded = true;
        }
        else
        {
            splitView.DisplayMode(splitViewDisplayMode);
        }
    }
}

void NavigationView::OnNavigationViewItemClicked(const winrt::NavigationViewItem& sender)
{
    OnNavigationViewItemInvoked(sender);
    sender.Focus(winrt::FocusState::Pointer);
}

void NavigationView::OnNavigationViewItemKeyDown(const winrt::IInspectable& sender, const winrt::KeyRoutedEventArgs& args)
{
    if ((args.OriginalKey() == winrt::VirtualKey::GamepadA
        || args.Key() == winrt::VirtualKey::Enter
        || args.Key() == winrt::VirtualKey::Space))
    {
        // Only handle those keys if the key is not being held down!
        if (!args.KeyStatus().WasKeyDown)
        {
            if (auto nvi = sender.try_as<winrt::NavigationViewItem>())
            {
                HandleKeyEventForNavigationViewItem(nvi, args);
            }
        }
    }
    else
    {
        if (auto nvi = sender.try_as<winrt::NavigationViewItem>())
        {
            HandleKeyEventForNavigationViewItem(nvi, args);
        }
    }
}

void NavigationView::HandleKeyEventForNavigationViewItem(const winrt::NavigationViewItem& nvi, const winrt::KeyRoutedEventArgs& args)
{
    const auto key = args.Key();
    switch (key)
    {
    case winrt::VirtualKey::Enter:
        args.Handled(true);
        OnNavigationViewItemInvoked(nvi);
        break;
    case winrt::VirtualKey::Space:
        {
            // Check if Alt key is pressed. If Alt+Space is pressed, don't handle it
            // to allow the system menu to be opened (Alt+Space is a system shortcut).
            const auto altState = winrt::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::VirtualKey::Menu);
            const bool isAltPressed = (altState & winrt::CoreVirtualKeyStates::Down) == winrt::CoreVirtualKeyStates::Down;
            
            if (!isAltPressed)
            {
                args.Handled(true);
                OnNavigationViewItemInvoked(nvi);
            }
        }
        break;
    case winrt::VirtualKey::Home:
        args.Handled(true);
        KeyboardFocusFirstItemFromItem(nvi);
        break;
    case winrt::VirtualKey::End:
        args.Handled(true);
        KeyboardFocusLastItemFromItem(nvi);
        break;
    case winrt::VirtualKey::Down:
        FocusNextDownItem(nvi, args);
        break;
    case winrt::VirtualKey::Up:
        FocusNextUpItem(nvi, args);
        break;
    }
}

void NavigationView::FocusNextUpItem(const winrt::NavigationViewItem& nvi, const winrt::KeyRoutedEventArgs& args)
{
    if (args.OriginalSource() != nvi)
    {
        return;
    }

    bool shouldHandleFocus = true;
    auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
    auto options = winrt::FindNextElementOptions();
    options.SearchRoot(this->XamlRoot().Content());
    auto const nextFocusableElement = winrt::FocusManager::FindNextElement(winrt::FocusNavigationDirection::Up, options);

    if (auto const nextFocusableNVI = nextFocusableElement.try_as<winrt::NavigationViewItem>())
    {

        auto const nextFocusableNVIImpl = winrt::get_self<NavigationViewItem>(nextFocusableNVI);

        if (nextFocusableNVIImpl->Depth() == nviImpl->Depth())
        {
            // If we not at the top of the list for our current depth and the item above us has children, check whether we should move focus onto a child
            if (DoesNavigationViewItemHaveChildren(nextFocusableNVI))
            {
                // Focus on last lowest level visible container
                if (auto const childRepeater = nextFocusableNVIImpl->GetRepeater())
                {
                    if (auto const lastFocusableElement = winrt::FocusManager::FindLastFocusableElement(childRepeater))
                    {
                        if (auto lastFocusableNVI = lastFocusableElement.try_as<winrt::Control>())
                        {
                            args.Handled(lastFocusableNVI.Focus(winrt::FocusState::Keyboard));
                        }
                    }
                    else
                    {
                        args.Handled(nextFocusableNVIImpl->Focus(winrt::FocusState::Keyboard));
                    }

                }
            }
            else
            {
                // Traversing up a list where XYKeyboardFocus will result in correct behavior
                shouldHandleFocus = false;
            }
        }
    }

    // We are at the top of the list, focus on parent
    if (shouldHandleFocus && !args.Handled() && nviImpl->Depth() > 0)
    {
        if (auto const parentContainer = GetParentNavigationViewItemForContainer(nvi))
        {
            args.Handled(parentContainer.Focus(winrt::FocusState::Keyboard));
        }
    }
}

// If item has focusable children, move focus to first focusable child, otherise just defer to default XYKeyboardFocus behavior
void NavigationView::FocusNextDownItem(const winrt::NavigationViewItem& nvi, const winrt::KeyRoutedEventArgs& args)
{
    if (args.OriginalSource() != nvi)
    {
        return;
    }

    if (DoesNavigationViewItemHaveChildren(nvi))
    {
        auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
        if (auto const childRepeater = nviImpl->GetRepeater())
        {
            auto const firstFocusableElement = winrt::FocusManager::FindFirstFocusableElement(childRepeater);
            if (auto controlFirst = firstFocusableElement.try_as<winrt::Control>())
            {
                args.Handled(controlFirst.Focus(winrt::FocusState::Keyboard));
            }
        }
    }
}

winrt::UIElement NavigationView::GetFirstFocusableElement(const winrt::ItemsRepeater& ir)
{
    if (ir == nullptr)
    {
        return nullptr;
    }

    if (auto itemsSourceView = ir.ItemsSourceView())
    {
        const auto lastIndex = itemsSourceView.Count() - 1;
        int index = 0;
        while (index <= lastIndex)
        {
            if (auto element = ir.TryGetElement(index))
            {
                if (SharedHelpers::IsFocusableElement(element)) { return element;  }
            }
            index++;
        }
    }
    return nullptr;
}

winrt::UIElement NavigationView::GetLastFocusableElement(const winrt::ItemsRepeater& ir)
{
    if (ir == nullptr)
    {
        return nullptr;
    }

    if (auto itemsSourceView = ir.ItemsSourceView())
    {
        auto index = itemsSourceView.Count() - 1;
        while (index >= 0)
        {
            if (auto element = ir.TryGetElement(index))
            {
                if (SharedHelpers::IsFocusableElement(element)) { return element;  }
            }
            index--;
        }
    }
    return nullptr;
}

void NavigationView::KeyboardFocusFirstItemFromItem(const winrt::NavigationViewItemBase& nvib)
{
    winrt::ItemsRepeater parentIR = nullptr;
    if (auto const nvi = m_lastItemExpandedIntoFlyout.get())
    {
        // Flyout is open, set focus on the first focusable item in flyout
        auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
        parentIR = nviImpl->GetRepeater();
    }
    else
    {
        parentIR = GetParentRootItemsRepeaterForContainer(nvib);
    }

    if (auto firstFocusableElement = GetFirstFocusableElement(parentIR))
    {
        if (auto controlFirst = firstFocusableElement.try_as<winrt::Control>())
        {
            controlFirst.Focus(winrt::FocusState::Keyboard);
        }
    }
}

void NavigationView::KeyboardFocusLastItemFromItem(const winrt::NavigationViewItemBase& nvib)
{
    winrt::ItemsRepeater parentIR = nullptr;
    if (auto const nvi = m_lastItemExpandedIntoFlyout.get())
    {
        // Flyout is open, set focus on the last focusable item in flyout
        auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
        parentIR = nviImpl->GetRepeater();
    }
    else
    {
        parentIR = GetParentRootItemsRepeaterForContainer(nvib);
    }

    if (auto lastFocusableElement = GetLastFocusableElement(parentIR))
    {
        if (auto control = lastFocusableElement.try_as<winrt::Control>())
        {
            control.Focus(winrt::FocusState::Keyboard);
        }
    }
}

void NavigationView::OnRepeaterGettingFocus(const winrt::IInspectable& sender, const winrt::GettingFocusEventArgs& args)
{
    // If the focused item leaves the bar to make room for the selected one, the repeater gives the focus to another item, which would be
    // invoked when the selection follows the focus. The focused item is in the overflow menu now, so focus the button of that menu.
    if (m_lastSelectedItemPendingAnimationInTopNav.get() && sender == m_topNavRepeater.get() && IsTopNavRepeaterLayoutInProgress())
    {
        if (auto const overflowButton = m_topNavOverflowButton.get())
        {
            args.TrySetNewFocusedElement(overflowButton);
        }
        return;
    }

    // Tab or Shift+Tab: focus entering a root repeater from outside goes to the selected item if it is in that repeater,
    // and focus moving within the same root repeater leaves it, whether or not an item is selected.
    if (m_TabKeyPrecedesFocusChange && args.InputDevice() == winrt::FocusInputDeviceKind::Keyboard)
    {
        if (auto const oldFocusedElement = args.OldFocusedElement())
        {
            if (auto const newRootItemsRepeater = sender.try_as<winrt::ItemsRepeater>())
            {
                auto const isFocusOutsideCurrentRootRepeater = [this, oldFocusedElement, newRootItemsRepeater]()
                {
                    bool isFocusOutsideCurrentRootRepeater = true;
                    auto treeWalkerCursor = oldFocusedElement;

                    // check if last focused element was in same root repeater
                    while (treeWalkerCursor)
                    {
                        if (auto oldFocusedNavigationItemBase = treeWalkerCursor.try_as<winrt::NavigationViewItemBase>())
                        {
                            auto const oldParentRootRepeater = GetParentRootItemsRepeaterForContainer(oldFocusedNavigationItemBase);
                            isFocusOutsideCurrentRootRepeater = oldParentRootRepeater != newRootItemsRepeater;
                            break;
                        }

                        treeWalkerCursor = winrt::VisualTreeHelper::GetParent(treeWalkerCursor);
                    }

                    return isFocusOutsideCurrentRootRepeater;
                }();

                auto const rootRepeaterForSelectedItem = [this]() -> winrt::ItemsRepeater
                {
                    if (!m_selectionModel.SelectedIndex())
                    {
                        return nullptr;
                    }
                    if (IsTopNavigationView())
                    {
                        return m_selectionModel.SelectedIndex().GetAt(0) == c_mainMenuBlockIndex ? m_topNavRepeater.get() : m_topNavFooterMenuRepeater.get();
                    }
                    return m_selectionModel.SelectedIndex().GetAt(0) == c_mainMenuBlockIndex ? m_leftNavRepeater.get() : m_leftNavFooterMenuRepeater.get();
                }();

                // If focus is coming from outside the root repeater,
                // and selected item is within current repeater
                // we should put focus on selected item
                if (newRootItemsRepeater == rootRepeaterForSelectedItem && isFocusOutsideCurrentRootRepeater)
                {
                    auto const selectedContainer = GetContainerForIndexPath(m_selectionModel.SelectedIndex(), true /* lastVisible */);
                    if (args.TrySetNewFocusedElement(selectedContainer))
                    {
                        args.Handled(true);
                    }
                }
                else if (!isFocusOutsideCurrentRootRepeater)
                {
                    // Tab or Shift-Tab from within the same root repeater should move focus outside it
                    auto navigationViewItemBase = args.NewFocusedElement().try_as<winrt::NavigationViewItemBase>();
                    if (navigationViewItemBase &&
                       (args.Direction() == winrt::FocusNavigationDirection::Previous ||
                        args.Direction() == winrt::FocusNavigationDirection::Next))
                    {
                        // We need to find the next tab stop outside the root repeater.
                        // winrt::FocusManager::FindNextElement will at first give us NavigationViewItems
                        // within the root repeater. This is why we need to set IsTabStop = false for
                        // the found the elements within the root repeater so that FindNextElement eventually
                        // finds an element outside the root repeater.
                        std::vector<winrt::NavigationViewItemBase> containersWithTabFocusOff{};

                        const winrt::FindNextElementOptions options;
                        options.SearchRoot(this->XamlRoot().Content());

                        auto nextElement = winrt::FocusManager::FindNextElement(args.Direction(), options);
                        while (auto nvib = nextElement.try_as<winrt::NavigationViewItemBase>())
                        {
                            // Verify the item is in the root repeater we are trying to leave
                            if (newRootItemsRepeater == GetParentRootItemsRepeaterForContainer(nvib))
                            {
                                nvib.IsTabStop(false);
                                // Keep track of the container so that we can re-enable tab stop once focus leaves
                                containersWithTabFocusOff.push_back(nvib);
                                nextElement = winrt::FocusManager::FindNextElement(args.Direction(), options);
                            }
                            else
                            {
                                break;
                            }
                        }

                        for (const auto& nvib : containersWithTabFocusOff)
                        {
                            nvib.IsTabStop(true);
                        }

                        // FindNextElement returns null when nothing outside the root repeater can take focus, and
                        // TrySetNewFocusedElement rejects null. Redirect to the root repeater instead: it isn't focusable,
                        // so focus goes to its first item (Tab) or last item (Shift+Tab) and the menu stays one tab stop.
                        if (!nextElement)
                        {
                            nextElement = newRootItemsRepeater;
                        }

                        if (args.TrySetNewFocusedElement(nextElement))
                        {
                            args.Handled(true);
                        }
                    }
                }
            }
        }
    }

    m_TabKeyPrecedesFocusChange = false;
}

void NavigationView::OnNavigationViewItemOnGotFocus(const winrt::IInspectable& sender, winrt::RoutedEventArgs const& e)
{
    if (auto nvi = sender.try_as<winrt::NavigationViewItem>())
    {
        // Achieve selection follows focus behavior
        if (IsNavigationViewListSingleSelectionFollowsFocus())
        {
            // if nvi is already selected we don't need to invoke it again
            // otherwise ItemInvoked fires twice when item was tapped
            // or fired when window gets focus
            if (nvi.SelectsOnInvoked() && !nvi.IsSelected())
            {
                if (IsTopNavigationView())
                {
                    if (auto parentIR = GetParentItemsRepeaterForContainer(nvi))
                    {
                        if (parentIR != m_topNavRepeaterOverflowView.get())
                        {
                            OnNavigationViewItemInvoked(nvi);
                        }
                    }
                }
                else
                {
                    OnNavigationViewItemInvoked(nvi);
                }
            }
        }
    }
}

void NavigationView::OnSettingsInvoked()
{
    auto settingsItem = m_settingsItem.get();
    if (settingsItem)
    {
        OnNavigationViewItemInvoked(settingsItem);
    }
}

void NavigationView::OnPreviewKeyDown(winrt::KeyRoutedEventArgs const& e)
{
    m_TabKeyPrecedesFocusChange = false;
    __super::OnPreviewKeyDown(e);
}

void NavigationView::OnKeyDown(winrt::KeyRoutedEventArgs const& e)
{
    const auto& eventArgs = e;
    const auto key = eventArgs.Key();

    bool handled = false;
    m_TabKeyPrecedesFocusChange = false;

    switch (key)
    {
    case winrt::VirtualKey::GamepadView:
        if (!IsPaneOpen() && !IsTopNavigationView())
        {
            OpenPane();
            handled = true;
        }
        break;
    case winrt::VirtualKey::GoBack:
    case winrt::VirtualKey::XButton1:
        if (IsPaneOpen() && IsLightDismissible())
        {
            handled = AttemptClosePaneLightly();
        }
        break;
    case winrt::VirtualKey::GamepadLeftShoulder:
        handled = BumperNavigation(-1);
        break;
    case winrt::VirtualKey::GamepadRightShoulder:
        handled = BumperNavigation(1);
        break;
    case winrt::VirtualKey::Tab:
        // arrow keys navigation through ItemsRepeater don't get here
        // so handle tab key to distinguish between tab focus and arrow focus navigation
        m_TabKeyPrecedesFocusChange = true;
        break;
    case winrt::VirtualKey::Left:
        const auto altState = winrt::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::VirtualKey::Menu);
        const bool isAltPressed = (altState & winrt::CoreVirtualKeyStates::Down) == winrt::CoreVirtualKeyStates::Down;

        if (isAltPressed && IsPaneOpen() && IsLightDismissible())
        {
            handled = AttemptClosePaneLightly();
        }

        break;
    }

    eventArgs.Handled(handled);

    __super::OnKeyDown(e);
}

bool NavigationView::BumperNavigation(int offset)
{
    // By passing an offset indicating direction (ideally 1 or -1, meaning right or left respectively)
    // we'll try to move focus to an item. We won't be moving focus to items in the overflow menu and this won't
    // work on left navigation, only dealing with the top primary list here and only with items that don't have
    // !SelectsOnInvoked set to true. If !SelectsOnInvoked is true, we'll skip the item and try focusing on the next one
    // that meets the conditions, in the same direction.
    const auto shoulderNavigationEnabledParamValue = ShoulderNavigationEnabled();
    const auto shoulderNavigationForcedDisabled = (shoulderNavigationEnabledParamValue == winrt::NavigationViewShoulderNavigationEnabled::Never);
    const auto shoulderNavigationOptionalDisabled = (shoulderNavigationEnabledParamValue == winrt::NavigationViewShoulderNavigationEnabled::WhenSelectionFollowsFocus
        && SelectionFollowsFocus() == winrt::NavigationViewSelectionFollowsFocus::Disabled);

    if (!IsTopNavigationView()
        || shoulderNavigationOptionalDisabled
        || shoulderNavigationForcedDisabled)
    {
        return false;
    }

    const auto shoulderNavigationSelectionFollowsFocusEnabled = (SelectionFollowsFocus() == winrt::NavigationViewSelectionFollowsFocus::Enabled
        && shoulderNavigationEnabledParamValue == winrt::NavigationViewShoulderNavigationEnabled::WhenSelectionFollowsFocus);

    const auto shoulderNavigationEnabled = (shoulderNavigationSelectionFollowsFocusEnabled
        || shoulderNavigationEnabledParamValue == winrt::NavigationViewShoulderNavigationEnabled::Always);

    if (!shoulderNavigationEnabled)
    {
        return false;
    }

    auto item = SelectedItem();

    if (item)
    {
        if (auto nvi = NavigationViewItemOrSettingsContentFromData(item))
        {
            auto indexPath = GetIndexPathForContainer(nvi);
            const auto isInFooter = indexPath.GetAt(0) == c_footerMenuBlockIndex;

            const auto indexInMainList = isInFooter ? -1 : indexPath.GetAt(1);
            const auto indexInFooter = isInFooter ? indexPath.GetAt(1) : -1;

            auto topNavRepeater = m_topNavRepeater.get();
            const auto topPrimaryListSize = m_topDataProvider.GetPrimaryListSize();

            auto footerRepeater = m_topNavFooterMenuRepeater.get();
            // Use the footer ItemsSourceView count so this works for both FooterMenuItems and
            // FooterMenuItemsSource (FooterMenuItems() is empty when FooterMenuItemsSource is bound).
            auto footerItemsSize = m_footerItemsSource ? m_footerItemsSource.Count() : 0;

            if (IsSettingsVisible())
            {
                footerItemsSize++;
            }

            if (indexInMainList >= 0)
            {

                if (SelectSelectableItemWithOffset(indexInMainList, offset, topNavRepeater, topPrimaryListSize))
                {
                    return true;
                }

                // No sutable item found in main list so try to select item in footer
                if (offset > 0)
                {
                    return SelectSelectableItemWithOffset(-1, offset, footerRepeater, footerItemsSize);
                }

                return false;
            }

            if (indexInFooter >= 0)
            {

                if (SelectSelectableItemWithOffset(indexInFooter, offset, footerRepeater, footerItemsSize))
                {
                    return true;
                }

                // No sutable item found in footer so try to select item in main list
                if (offset < 0)
                {
                    return SelectSelectableItemWithOffset(topPrimaryListSize, offset, topNavRepeater, topPrimaryListSize);
                }
            }
        }
    }

    return false;
}

bool NavigationView::SelectSelectableItemWithOffset(int startIndex, int offset, winrt::ItemsRepeater const& repeater, int repeaterCollectionSize)
{
    startIndex += offset;
    while (startIndex > -1 && startIndex < repeaterCollectionSize)
    {
        auto newItem = repeater.TryGetElement(startIndex);
        if (auto newNavViewItem = newItem.try_as<winrt::NavigationViewItem>())
        {
            // This is done to skip Separators or other items that are not NavigationViewItems
            if (winrt::get_self<NavigationViewItem>(newNavViewItem)->SelectsOnInvoked())
            {
                newNavViewItem.IsSelected(true);
                return true;
            }
        }

        startIndex += offset;
    }
    return false;
}

winrt::IInspectable NavigationView::MenuItemFromContainer(winrt::DependencyObject const& container)
{
    if (container)
    {
        if (auto const nvib = container.try_as<winrt::NavigationViewItemBase>())
        {
            if (auto const parentRepeater = GetParentItemsRepeaterForContainer(nvib))
            {
                auto const containerIndex = parentRepeater.GetElementIndex(nvib);
                if (containerIndex >= 0)
                {
                    return GetItemFromIndex(parentRepeater, containerIndex);
                }
            }
        }
    }
    return nullptr;
}

winrt::DependencyObject NavigationView::ContainerFromMenuItem(winrt::IInspectable const& item)
{
    if (const auto& data = item)
    {
        return NavigationViewItemBaseOrSettingsContentFromData(item);
    }

    return nullptr;
}

void NavigationView::OnTopNavDataSourceChanged(winrt::NotifyCollectionChangedEventArgs const& args)
{
    ++m_topDataProviderChangeGeneration;

    CloseTopNavigationViewFlyout();

    // Assume that raw data doesn't change very often for navigationview.
    // So here is a simple implementation and for each data item change, it request a layout change
    // update this in the future if there is performance problem

    // If it's Uninitialized, it means that we didn't start the layout yet.
    if (m_topNavigationMode != TopNavigationViewLayoutState::Uninitialized)
    {
        m_topDataProvider.MoveAllItemsToPrimaryList();
    }

    m_lastSelectedItemPendingAnimationInTopNav.set(nullptr);

    // An app can select the new item in its own handler of this change, before the lists and the selection model know it. HasPendingChange
    // cannot tell that for a replaced item, because the number of items is the same.
    if (args.Action() == winrt::NotifyCollectionChangedAction::Replace)
    {
        if (auto const selectedItem = SelectedItem())
        {
            QueueDeferredOverflowPromotion(selectedItem);
        }
    }
}

int NavigationView::GetNavigationViewItemCountInPrimaryList()
{
    return m_topDataProvider.GetNavigationViewItemCountInPrimaryList();
}

int NavigationView::GetNavigationViewItemCountInTopNav()
{
    return m_topDataProvider.GetNavigationViewItemCountInTopNav();
}

winrt::SplitView NavigationView::GetSplitView()
{
    return m_rootSplitView.get();
}

void NavigationView::TopNavigationViewItemContentChanged(bool forceInvalidateWidthCache)
{
    if (m_appliedTemplate)
    {
        if (forceInvalidateWidthCache || !MenuItemsSource())
        {
            m_topDataProvider.InvalidWidthCache();
        }
        InvalidateMeasure();
    }
}

void NavigationView::OnAccessKeyInvoked(winrt::IInspectable const& sender, winrt::AccessKeyInvokedEventArgs const& args)
{
    if (args.Handled())
    {
        return;
    }

    // For topnav, invoke Morebutton, otherwise togglebutton
    auto button = IsTopNavigationView() ? m_topNavOverflowButton.get() : m_paneToggleButton.get();
    if (button)
    {
        if (auto peer = winrt::FrameworkElementAutomationPeer::FromElement(button).try_as<winrt::ButtonAutomationPeer>())
        {
            peer.Invoke();
            args.Handled(true);
        }
    }
}

winrt::NavigationTransitionInfo NavigationView::CreateNavigationTransitionInfo(NavigationRecommendedTransitionDirection recommendedTransitionDirection)
{
    // In current implementation, if click is from overflow item, just recommend FromRight Slide animation.
    if (recommendedTransitionDirection == NavigationRecommendedTransitionDirection::FromOverflow)
    {
        recommendedTransitionDirection = NavigationRecommendedTransitionDirection::FromRight;
    }

    if ((recommendedTransitionDirection == NavigationRecommendedTransitionDirection::FromLeft
        || recommendedTransitionDirection == NavigationRecommendedTransitionDirection::FromRight))
    {
        winrt::SlideNavigationTransitionInfo sliderNav;
        const winrt::SlideNavigationTransitionEffect effect =
            recommendedTransitionDirection == NavigationRecommendedTransitionDirection::FromRight ?
            winrt::SlideNavigationTransitionEffect::FromRight :
            winrt::SlideNavigationTransitionEffect::FromLeft;


        sliderNav.Effect(effect);
        return sliderNav;
    }
    else
    {
        winrt::EntranceNavigationTransitionInfo defaultInfo;
        return defaultInfo;
    }
}

NavigationRecommendedTransitionDirection NavigationView::GetRecommendedTransitionDirection(winrt::DependencyObject const& prev, winrt::DependencyObject const& next)
{
    auto recommendedTransitionDirection = NavigationRecommendedTransitionDirection::Default;
    auto ir = m_topNavRepeater.get();

    if (prev && next && ir)
    {
        auto prevIndexPath = GetIndexPathForContainer(prev.try_as<winrt::NavigationViewItemBase>());
        auto nextIndexPath = GetIndexPathForContainer(next.try_as<winrt::NavigationViewItemBase>());

        const auto compare = prevIndexPath.CompareTo(nextIndexPath);

        switch (compare)
        {
            case -1:
                recommendedTransitionDirection = NavigationRecommendedTransitionDirection::FromRight;
                break;
            case 1:
                recommendedTransitionDirection = NavigationRecommendedTransitionDirection::FromLeft;
                break;
            default:
                recommendedTransitionDirection = NavigationRecommendedTransitionDirection::Default;
                break;
        }
    }
    return recommendedTransitionDirection;
}

NavigationViewTemplateSettings* NavigationView::GetTemplateSettings()
{
    return winrt::get_self<NavigationViewTemplateSettings>(TemplateSettings());
}

bool NavigationView::IsNavigationViewListSingleSelectionFollowsFocus()
{
    return (SelectionFollowsFocus() == winrt::NavigationViewSelectionFollowsFocus::Enabled);
}

void NavigationView::UpdateSingleSelectionFollowsFocusTemplateSetting()
{
    GetTemplateSettings()->SingleSelectionFollowsFocus(IsNavigationViewListSingleSelectionFollowsFocus());
}

void NavigationView::OnMenuItemsSourceCollectionChanged(const winrt::IInspectable&, const winrt::IInspectable&)
{
    // Owners can only select preselected descendants once the template is applied, which also propagates ownership.
    if (m_appliedTemplate)
    {
        NavigationViewItemBase::SetNavigationViewParentForItems(m_menuItemsSource, *this);
    }
    if (!IsTopNavigationView())
    {
        UpdatePaneLayout();
    }
}

void NavigationView::OnSelectedItemPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{

    const auto newItem = args.NewValue();
    const auto oldItem = args.OldValue();
    const auto generation = m_selectionChangeGeneration;
    auto const selectionOwnershipLost = [this, generation, &newItem]()
    {
        return m_selectionChangeGeneration != generation || SelectedItem() != newItem;
    };

    // Invalidate any previously queued deferred promotion when a new selection transition starts.
    m_pendingDeferredOverflowPromotionItem = nullptr;

    // Consume deferred overflow-parent suppression for this initiating transition only,
    // so a nested SelectedItem assignment inside SelectionChanged/ItemInvoked still promotes.
    const bool isDeferredOverflowParent =
        newItem && m_deferredOverflowParentSelectionItem && m_deferredOverflowParentSelectionItem == newItem;
    if (isDeferredOverflowParent)
    {
        m_deferredOverflowParentSelectionItem = nullptr;
    }

    bool promotedFromOverflow = false;
    if (m_appliedTemplate && IsTopNavigationView())
    {
        if (auto const pendingItem = m_lastSelectedItemPendingAnimationInTopNav.get())
        {
            if (pendingItem != newItem)
            {
                const int pendingTopIndex = newItem ? GetTopLevelIndexForItem(newItem) : s_itemNotFound;
                if (selectionOwnershipLost())
                {
                    UnselectPrevItem(oldItem, SelectedItem());
                    return;
                }
                const int existingPendingIndex = m_topDataProvider.IndexOf(pendingItem);
                if (selectionOwnershipLost())
                {
                    UnselectPrevItem(oldItem, SelectedItem());
                    return;
                }
                if (pendingTopIndex == s_itemNotFound || existingPendingIndex != pendingTopIndex)
                {
                    m_lastSelectedItemPendingAnimationInTopNav.set(nullptr);
                }
            }
        }

        const bool hasPendingChange = newItem && m_topDataProvider.HasPendingChange();
        // The size comes from the source of the app, which can select another item when it is read.
        if (selectionOwnershipLost())
        {
            UnselectPrevItem(oldItem, SelectedItem());
            return;
        }

        if (hasPendingChange)
        {
            QueueDeferredOverflowPromotion(newItem);
        }
        else if (newItem && !isDeferredOverflowParent && HasTopNavigationViewItemNotInPrimaryList())
        {
            int overflowIndex = GetTopLevelIndexForItem(newItem);
            if (selectionOwnershipLost())
            {
                UnselectPrevItem(oldItem, SelectedItem());
                return;
            }
            // An item that stays in the open menu moves when the menu closes. One that was selected before does not have to move any more.
            m_moveTopNavOverflowItemOnFlyoutClose = IsParentInOpenOverflowMenu(overflowIndex);
            if (!m_moveTopNavOverflowItemOnFlyoutClose && overflowIndex != s_itemNotFound && !m_topDataProvider.IsItemInPrimaryList(overflowIndex))
            {
                if (IsTopNavRepeaterLayoutInProgress())
                {
                    QueueDeferredOverflowPromotion(newItem);
                }
                else
                {
                    CloseTopNavigationViewFlyout();

                    // Flyout.Closing handlers may mutate SelectedItem (including switching away and back) or the items source.
                    if (selectionOwnershipLost())
                    {
                        UnselectPrevItem(oldItem, SelectedItem());
                        return;
                    }

                    overflowIndex = GetTopLevelIndexForItem(newItem);
                    if (selectionOwnershipLost())
                    {
                        UnselectPrevItem(oldItem, SelectedItem());
                        return;
                    }
                    if (overflowIndex != s_itemNotFound && !m_topDataProvider.IsItemInPrimaryList(overflowIndex))
                    {
                        // Deselect oldItem before moving items out of primary so recycled data-bound containers do not retain IsSelected.
                        UnselectPrevItem(oldItem, newItem);
                        if (selectionOwnershipLost())
                        {
                            InvalidateTopNavPrimaryLayout();
                            return;
                        }

                        overflowIndex = GetTopLevelIndexForItem(newItem);
                        if (selectionOwnershipLost())
                        {
                            InvalidateTopNavPrimaryLayout();
                            return;
                        }
                        if (overflowIndex != s_itemNotFound && !m_topDataProvider.IsItemInPrimaryList(overflowIndex))
                        {
                            auto const itemBeingMoved = m_topDataProvider.GetAt(overflowIndex);
                            if (selectionOwnershipLost())
                            {
                                UnselectPrevItem(oldItem, SelectedItem());
                                InvalidateTopNavPrimaryLayout();
                                return;
                            }
                            promotedFromOverflow = true;
                            PromoteOverflowItemToPrimary(itemBeingMoved, overflowIndex, oldItem);

                            if (selectionOwnershipLost())
                            {
                                UnselectPrevItem(oldItem, SelectedItem());
                                InvalidateTopNavPrimaryLayout();
                                return;
                            }
                        }
                    }
                }
            }
        }
    }

    ChangeSelection(oldItem, newItem);

    if (m_appliedTemplate && IsTopNavigationView())
    {
        // A newly selected data-bound hierarchical child is only resolved into m_selectionModel during ChangeSelection;
        // if its top-level ancestor is still in overflow, promote it now.
        if (!promotedFromOverflow &&
            newItem &&
            !isDeferredOverflowParent &&
            !m_topDataProvider.HasPendingChange() &&
            SelectedItem() == newItem &&
            HasTopNavigationViewItemNotInPrimaryList())
        {
            const auto postSyncGeneration = m_selectionChangeGeneration;
            int postSyncIndex = GetTopLevelIndexForItem(newItem);
            if (IsParentInOpenOverflowMenu(postSyncIndex))
            {
                m_moveTopNavOverflowItemOnFlyoutClose = true;
            }
            else if (m_selectionChangeGeneration == postSyncGeneration &&
                SelectedItem() == newItem &&
                postSyncIndex != s_itemNotFound &&
                !m_topDataProvider.IsItemInPrimaryList(postSyncIndex))
            {
                m_moveTopNavOverflowItemOnFlyoutClose = false;
                if (IsTopNavRepeaterLayoutInProgress())
                {
                    QueueDeferredOverflowPromotion(newItem);
                }
                else
                {
                    CloseTopNavigationViewFlyout();
                    if (m_selectionChangeGeneration == postSyncGeneration && SelectedItem() == newItem)
                    {
                        postSyncIndex = GetTopLevelIndexForItem(newItem);
                        if (m_selectionChangeGeneration == postSyncGeneration &&
                            SelectedItem() == newItem &&
                            postSyncIndex != s_itemNotFound &&
                            !m_topDataProvider.IsItemInPrimaryList(postSyncIndex))
                        {
                            auto const itemBeingMoved = m_topDataProvider.GetAt(postSyncIndex);
                            if (m_selectionChangeGeneration == postSyncGeneration && SelectedItem() == newItem)
                            {
                                promotedFromOverflow = true;
                                PromoteOverflowItemToPrimary(itemBeingMoved, postSyncIndex, oldItem);
                            }
                        }
                    }
                }
            }
        }

        if (promotedFromOverflow || !m_layoutUpdatedToken ||
            (newItem && m_topDataProvider.IndexOf(newItem) != s_itemNotFound && m_topDataProvider.IndexOf(newItem, NavigationViewSplitVectorID::PrimaryList) == s_itemNotFound)) // selection is in overflow
        {
            InvalidateTopNavPrimaryLayout();
        }
    }
}

void NavigationView::SetSelectedItemAndExpectItemInvokeWhenSelectionChangedIfNotInvokedFromAPI(winrt::IInspectable const& item)
{
    SelectedItem(item);
}

void NavigationView::ChangeSelectStatusForItem(winrt::IInspectable const& item, bool selected)
{
    if (auto container = NavigationViewItemOrSettingsContentFromData(item))
    {
        // If we unselect an item, ListView doesn't tolerate setting the SelectedItem to nullptr.
        // Instead we remove IsSelected from the item itself, and it make ListView to unselect it.
        // If we select an item, we follow the unselect to simplify the code.
        container.IsSelected(selected);
    }
    else if (selected)
    {
        // If we are selecting an item and have not found a realized container for it,
        // we may need to manually resolve a container for this in order to update the
        // SelectionModel's selected IndexPath.
        const auto generation = m_selectionChangeGeneration;
        auto const ip = GetIndexPathOfItem(item);
        if (m_selectionChangeGeneration == generation && SelectedItem() == item && ip && ip.GetSize() > 0)
        {
            // The SelectedItem property has already been updated. So we want to block any logic from executing
            // in the SelectionModel selection changed callback.
            auto scopeGuard = gsl::finally([this]()
                {
                    m_shouldIgnoreNextSelectionChange = false;
                });
            m_shouldIgnoreNextSelectionChange = true;
            UpdateSelectionModelSelection(ip);
        }
    }
}

bool NavigationView::IsSettingsItem(winrt::IInspectable const& item)
{
    bool isSettingsItem = false;
    if (item)
    {
        if (auto settingItem = m_settingsItem.get())
        {
            isSettingsItem = (settingItem == item) || (settingItem.Content() == item);
        }
    }
    return isSettingsItem;
}

void NavigationView::UnselectPrevItem(winrt::IInspectable const& prevItem, winrt::IInspectable const& nextItem)
{
    if (prevItem && prevItem != nextItem)
    {
        auto scopeGuard = gsl::finally([this, setIgnoreNextSelectionChangeToFalse = !m_shouldIgnoreNextSelectionChange]()
        {
            if (setIgnoreNextSelectionChangeToFalse)
            {
                m_shouldIgnoreNextSelectionChange = false;
            }
        });
        m_shouldIgnoreNextSelectionChange = true;
        ChangeSelectStatusForItem(prevItem, false /*selected*/);
    }
}

void NavigationView::CloseTopNavigationViewFlyout()
{
    if (auto button = m_topNavOverflowButton.get())
    {
        if (auto flyout = button.Flyout())
        {
            flyout.Hide();
        }
    }
}

// Returns true if the item has children and is in the overflow menu, and the menu is open. The menu stays open to show the children then,
// and the item moves into the bar when the menu closes.
bool NavigationView::IsParentInOpenOverflowMenu(int topLevelIndex)
{
    auto const button = m_topNavOverflowButton.get();
    auto const flyout = button ? button.Flyout() : nullptr;
    if (flyout && flyout.IsOpen())
    {
        auto const container = GetContainerForIndex(topLevelIndex, false /*inFooter*/).try_as<winrt::NavigationViewItem>();
        return container && !m_topDataProvider.IsItemInPrimaryList(topLevelIndex) && DoesNavigationViewItemHaveChildren(container);
    }
    return false;
}

void NavigationView::UpdateVisualState(bool useTransitions)
{
    if (m_appliedTemplate)
    {
        const auto box = AutoSuggestBox();
        winrt::VisualStateManager::GoToState(*this, box ? L"AutoSuggestBoxVisible" : L"AutoSuggestBoxCollapsed", false /*useTransitions*/);

        const bool isVisible = IsSettingsVisible();
        winrt::VisualStateManager::GoToState(*this, isVisible ? L"SettingsVisible" : L"SettingsCollapsed", false /*useTransitions*/);

        if (IsTopNavigationView())
        {
            UpdateVisualStateForOverflowButton();
        }
        else
        {
            UpdateLeftNavigationOnlyVisualState(useTransitions);
        }
    }
}

void NavigationView::UpdateVisualStateForOverflowButton()
{
    auto state = (OverflowLabelMode() == winrt::NavigationViewOverflowLabelMode::MoreLabel) ?
        L"OverflowButtonWithLabel" :
        L"OverflowButtonNoLabel";
    winrt::VisualStateManager::GoToState(*this, state, false /* useTransitions*/);
}

void NavigationView::UpdateLeftNavigationOnlyVisualState(bool useTransitions)
{
    const bool isToggleButtonVisible = IsPaneToggleButtonVisible();
    winrt::VisualStateManager::GoToState(*this, isToggleButtonVisible || !m_isLeftPaneTitleEmpty ? L"TogglePaneButtonVisible" : L"TogglePaneButtonCollapsed", false /*useTransitions*/);
}

void NavigationView::SetNavigationViewItemBaseRevokers(const winrt::NavigationViewItemBase& nvib)
{
    auto nvibRevokers = winrt::make_self<NavigationViewItemBaseRevokers>();
    nvibRevokers->visibilityRevoker = RegisterPropertyChanged(nvib, winrt::UIElement::VisibilityProperty(), { this, &NavigationView::OnNavigationViewItemBaseVisibilityPropertyChanged });
    nvib.SetValue(s_NavigationViewItemBaseRevokersProperty, nvibRevokers.as<winrt::IInspectable>());
    m_itemsWithRevokerObjects.insert(nvib);
}

void NavigationView::SetNavigationViewItemRevokers(const winrt::NavigationViewItem& nvi)
{
    if (auto const revokers = nvi.GetValue(s_NavigationViewItemBaseRevokersProperty))
    {
        if (auto const revokersAsNVIBR = revokers.try_as<NavigationViewItemBaseRevokers>()) 
        {
            revokersAsNVIBR->keyDownRevoker = nvi.KeyDown(winrt::auto_revoke, { this, &NavigationView::OnNavigationViewItemKeyDown });
            revokersAsNVIBR->gotFocusRevoker = nvi.GotFocus(winrt::auto_revoke, { this, &NavigationView::OnNavigationViewItemOnGotFocus });
            revokersAsNVIBR->isSelectedRevoker = RegisterPropertyChanged(nvi, winrt::NavigationViewItemBase::IsSelectedProperty(), { this, &NavigationView::OnNavigationViewItemIsSelectedPropertyChanged });
            revokersAsNVIBR->isExpandedRevoker = RegisterPropertyChanged(nvi, winrt::NavigationViewItem::IsExpandedProperty(), { this, &NavigationView::OnNavigationViewItemExpandedPropertyChanged });
        }
    }
}

void NavigationView::ClearNavigationViewItemBaseRevokers(const winrt::NavigationViewItemBase& nvib)
{
    RevokeAndClearNavigationViewItemBaseRevokers(nvib);
    m_itemsWithRevokerObjects.erase(nvib);
}

void NavigationView::ClearAllNavigationViewItemBaseRevokers() noexcept
{
    // Swap into a local first so the member is cleared before iterating, avoiding mutation during iteration.
    std::set<winrt::NavigationViewItemBase> itemsWithRevokers;
    itemsWithRevokers.swap(m_itemsWithRevokerObjects);

    for (const auto& nvib : itemsWithRevokers)
    {
        // Only revoke here (no SetValue): the items are being destroyed, so writing the attached property back is pointless and would just add shutdown noise.
        if (nvib)
        {
            try
            {
                RevokeNavigationViewItemBaseRevokers(nvib);
            }
            catch (...) {}
        }
    }
}

void NavigationView::RevokeAndClearNavigationViewItemBaseRevokers(const winrt::NavigationViewItemBase& nvib)
{
    RevokeNavigationViewItemBaseRevokers(nvib);
    // Clear the attached property at the ABI level; a projected SetValue on a disconnected peer throws hresult_error noise.
    TrySetDependencyPropertyValue(nvib, s_NavigationViewItemBaseRevokersProperty, nullptr);
}

void NavigationView::RevokeNavigationViewItemBaseRevokers(const winrt::NavigationViewItemBase& nvib)
{
    // Read the attached property at the ABI level; a projected GetValue on a disconnected peer throws hresult_error noise.
    winrt::IInspectable value = nullptr;
    if (TryGetDependencyPropertyValue(nvib, s_NavigationViewItemBaseRevokersProperty, value) && value)
    {
        if (auto const revokersAsNVIBR = value.try_as<NavigationViewItemBaseRevokers>())
        {
            revokersAsNVIBR->RevokeAll();
        }
    }
}

void NavigationView::InvalidateTopNavPrimaryLayout()
{
    if (m_appliedTemplate && IsTopNavigationView())
    {
        InvalidateMeasure();
    }
}

float NavigationView::MeasureTopNavigationViewDesiredWidth(winrt::Size const& availableSize)
{
    return LayoutUtils::MeasureAndGetDesiredWidthFor(m_topNavGrid.get(), availableSize);
}

float NavigationView::MeasureTopNavMenuItemsHostDesiredWidth(winrt::Size const& availableSize)
{
    return LayoutUtils::MeasureAndGetDesiredWidthFor(m_topNavRepeater.get(), availableSize);
}

float NavigationView::GetTopNavigationViewActualWidth()
{
    const double width = LayoutUtils::GetActualWidthFor(m_topNavGrid.get());
    MUX_ASSERT(width < std::numeric_limits<float>::max());
    return static_cast<float>(width);
}

bool NavigationView::HasTopNavigationViewItemNotInPrimaryList()
{
    return m_topDataProvider.GetPrimaryListSize() != m_topDataProvider.Size();
}

void NavigationView::ResetAndRearrangeTopNavItems(winrt::Size const& availableSize)
{
    if (HasTopNavigationViewItemNotInPrimaryList())
    {
        m_topDataProvider.MoveAllItemsToPrimaryList();
    }
    ArrangeTopNavItems(availableSize);
}

void NavigationView::HandleTopNavigationMeasureOverride(winrt::Size const& availableSize)
{
    const bool prevMeasureInProgress = m_isTopNavMeasureInProgress;
    m_isTopNavMeasureInProgress = true;
    auto restoreMeasureInProgress = gsl::finally([this, prevMeasureInProgress]()
    {
        m_isTopNavMeasureInProgress = prevMeasureInProgress;
    });

    // Determine if TopNav is in Overflow
    if (HasTopNavigationViewItemNotInPrimaryList())
    {
        HandleTopNavigationMeasureOverrideOverflow(availableSize);
    }
    else
    {
        HandleTopNavigationMeasureOverrideNormal(availableSize);
    }

    if (m_topNavigationMode == TopNavigationViewLayoutState::Uninitialized)
    {
        m_topNavigationMode = TopNavigationViewLayoutState::Initialized;
    }
}

void NavigationView::HandleTopNavigationMeasureOverrideNormal(const winrt::Windows::Foundation::Size& availableSize)
{
    const auto desiredWidth = MeasureTopNavigationViewDesiredWidth(LayoutUtils::c_infSize);
    if (desiredWidth > availableSize.Width)
    {
        ResetAndRearrangeTopNavItems(availableSize);
    }
}

void NavigationView::HandleTopNavigationMeasureOverrideOverflow(const winrt::Windows::Foundation::Size& availableSize)
{
    const auto desiredWidth = MeasureTopNavigationViewDesiredWidth(LayoutUtils::c_infSize);
    if (desiredWidth > availableSize.Width)
    {
        ShrinkTopNavigationSize(desiredWidth, availableSize);
    }
    else if (desiredWidth < availableSize.Width)
    {
        const auto fullyRecoverWidth = m_topDataProvider.WidthRequiredToRecoveryAllItemsToPrimary();
        if (availableSize.Width >= desiredWidth + fullyRecoverWidth + m_topNavigationRecoveryGracePeriodWidth)
        {
            // It's possible to recover from Overflow to Normal state, so we restart the MeasureOverride from first step
            ResetAndRearrangeTopNavItems(availableSize);
        }
        else
        {
            auto movableItems = FindMovableItemsRecoverToPrimaryList(availableSize.Width - desiredWidth, {}/*includeItems*/);
            m_topDataProvider.MoveItemsToPrimaryList(movableItems);
        }
    }
}

void NavigationView::ArrangeTopNavItems(winrt::Size const& availableSize)
{
    SetOverflowButtonVisibility(winrt::Visibility::Collapsed);
    const auto desiredWidth = MeasureTopNavigationViewDesiredWidth(LayoutUtils::c_infSize);
    if (!(desiredWidth < availableSize.Width))
    {
        // overflow
        SetOverflowButtonVisibility(winrt::Visibility::Visible);
        const auto desiredWidthForOverflowButton = MeasureTopNavigationViewDesiredWidth(LayoutUtils::c_infSize);

        MUX_ASSERT(desiredWidthForOverflowButton >= desiredWidth);
        m_topDataProvider.OverflowButtonWidth(desiredWidthForOverflowButton - desiredWidth);

        ShrinkTopNavigationSize(desiredWidthForOverflowButton, availableSize);
    }
}

void NavigationView::SetOverflowButtonVisibility(winrt::Visibility const& visibility)
{
    if (visibility != TemplateSettings().OverflowButtonVisibility())
    {
        GetTemplateSettings()->OverflowButtonVisibility(visibility);
    }
}

// Returns True while the repeater, or one with children of its items, runs its layout or processes a change of its source. Recycling a
// container takes the source away from the repeater with its children, which that repeater does not allow then.
static bool IsRepeaterBusy(const winrt::ItemsRepeater& repeater)
{
    if (!repeater)
    {
        return false;
    }

    auto const repeaterImpl = winrt::get_self<ItemsRepeater>(repeater);
    if (repeaterImpl->IsLayoutInProgress() || repeaterImpl->IsProcessingCollectionChange())
    {
        return true;
    }

    for (auto const& child : repeaterImpl->Children())
    {
        auto const nvi = child.try_as<winrt::NavigationViewItem>();
        if (nvi && IsRepeaterBusy(winrt::get_self<NavigationViewItem>(nvi)->GetRepeater()))
        {
            return true;
        }
    }

    return false;
}

bool NavigationView::IsTopNavRepeaterLayoutInProgress() const
{
    return m_isTopNavMeasureInProgress || IsRepeaterBusy(m_topNavRepeater.get()) || IsRepeaterBusy(m_topNavRepeaterOverflowView.get());
}

void NavigationView::QueueDeferredOverflowPromotion(winrt::IInspectable const& expectedSelectedItem)
{
    m_pendingDeferredOverflowPromotionItem = expectedSelectedItem;
    if (m_isDeferredOverflowPromotionQueued)
    {
        return;
    }

    if (auto dispatcherQueue = DispatcherQueue())
    {
        m_isDeferredOverflowPromotionQueued = true;
        auto const weakThis = winrt::make_weak(static_cast<winrt::NavigationView>(*this));
        if (!dispatcherQueue.TryEnqueue([weakThis]()
        {
            if (auto const strongThis = weakThis.get())
            {
                auto const navView = winrt::get_self<NavigationView>(strongThis);
                auto const expectedSelectedItem = std::exchange(navView->m_pendingDeferredOverflowPromotionItem, nullptr);
                navView->m_isDeferredOverflowPromotionQueued = false;

                if (!navView->m_appliedTemplate ||
                    !navView->IsTopNavigationView() ||
                    !expectedSelectedItem ||
                    navView->SelectedItem() != expectedSelectedItem)
                {
                    return;
                }

                if (navView->IsTopNavRepeaterLayoutInProgress())
                {
                    navView->QueueDeferredOverflowPromotion(expectedSelectedItem);
                    return;
                }

                const auto generation = navView->m_selectionChangeGeneration;

                // If the item was selected while a source change was pending, the selection model and the container did not know it yet.
                if (navView->m_selectionModel && !winrt::get_self<SelectionModel>(navView->m_selectionModel)->IsSelectedItem(expectedSelectedItem))
                {
                    navView->UpdateSelectionModelSelectionForSelectedItem(expectedSelectedItem);
                }
                auto const container = navView->NavigationViewItemOrSettingsContentFromData(expectedSelectedItem);

                // Both calls can use the app's items source, and the app can select another item there.
                if (container && navView->m_selectionChangeGeneration == generation && navView->SelectedItem() == expectedSelectedItem)
                {
                    container.IsSelected(true);
                }

                if (navView->m_selectionChangeGeneration != generation ||
                    navView->SelectedItem() != expectedSelectedItem ||
                    !navView->HasTopNavigationViewItemNotInPrimaryList())
                {
                    return;
                }

                // Verify the target is still in overflow before dismissing the flyout or clearing
                // any deferred move state (layout may have already moved it into primary on resize).
                int overflowIndex = navView->GetTopLevelIndexForItem(expectedSelectedItem);
                if (navView->m_selectionChangeGeneration != generation ||
                    navView->SelectedItem() != expectedSelectedItem ||
                    overflowIndex == s_itemNotFound ||
                    navView->m_topDataProvider.IsItemInPrimaryList(overflowIndex))
                {
                    return;
                }

                navView->m_moveTopNavOverflowItemOnFlyoutClose = false;
                navView->CloseTopNavigationViewFlyout();
                if (navView->m_selectionChangeGeneration != generation || navView->SelectedItem() != expectedSelectedItem)
                {
                    return;
                }

                overflowIndex = navView->GetTopLevelIndexForItem(expectedSelectedItem);
                if (navView->m_selectionChangeGeneration != generation ||
                    navView->SelectedItem() != expectedSelectedItem ||
                    overflowIndex == s_itemNotFound ||
                    navView->m_topDataProvider.IsItemInPrimaryList(overflowIndex))
                {
                    return;
                }

                auto const itemBeingMoved = navView->m_topDataProvider.GetAt(overflowIndex);
                if (navView->m_selectionChangeGeneration != generation || navView->SelectedItem() != expectedSelectedItem)
                {
                    return;
                }

                // If deferred promotion is moving a data-bound item whose overflow container is already
                // realized and marked IsSelected, clear IsSelected before recycling while suppressing
                // container-to-model deselection ONLY for this recycling container (so an app callback
                // selecting another realized item still runs). Leave containers of compiled templates alone:
                // a two-way {x:Bind} would write the value to the item, which is still selected.
                if (auto const overflowRepeater = navView->m_topNavRepeaterOverflowView.get())
                {
                    const int overflowListIndex = navView->m_topDataProvider.ConvertOriginalIndexToIndex(overflowIndex);
                    auto const realizedOverflow = overflowRepeater.TryGetElement(overflowListIndex).try_as<winrt::NavigationViewItem>();
                    if (realizedOverflow &&
                        realizedOverflow != itemBeingMoved &&
                        realizedOverflow.IsSelected() &&
                        !realizedOverflow.GetBindingExpression(winrt::NavigationViewItemBase::IsSelectedProperty()) &&
                        !CachedVisualTreeHelpers::GetDataTemplateComponent(realizedOverflow))
                    {
                        auto restoreRecycling = gsl::finally([navView, prevContainer = navView->m_recyclingOverflowContainer.get()]()
                        {
                            navView->m_recyclingOverflowContainer.set(prevContainer);
                        });
                        navView->m_recyclingOverflowContainer.set(realizedOverflow);
                        realizedOverflow.IsSelected(false);

                        // An app IsSelected property-changed callback may have redirected or cleared SelectedItem,
                        // or mutated the source collection so overflowIndex is stale.
                        if (navView->m_selectionChangeGeneration != generation || navView->SelectedItem() != expectedSelectedItem)
                        {
                            return;
                        }
                        overflowIndex = navView->m_topDataProvider.IndexOf(itemBeingMoved);
                        if (navView->m_selectionChangeGeneration != generation ||
                            navView->SelectedItem() != expectedSelectedItem ||
                            overflowIndex == s_itemNotFound ||
                            navView->m_topDataProvider.IsItemInPrimaryList(overflowIndex))
                        {
                            return;
                        }
                    }
                }

                navView->PromoteOverflowItemToPrimary(itemBeingMoved, overflowIndex, nullptr);
                navView->InvalidateTopNavPrimaryLayout();
            }
        }))
        {
            m_isDeferredOverflowPromotionQueued = false;
            m_pendingDeferredOverflowPromotionItem = nullptr;
        }
    }
}

void NavigationView::PromoteOverflowItemToPrimary(
    winrt::IInspectable const& itemBeingMoved,
    int selectedOverflowItemIndex,
    winrt::IInspectable const& previousSelectedItem)
{
    const auto generation = m_selectionChangeGeneration;
    auto const expectedSelectedItem = SelectedItem();
    auto const ownershipLost = [this, generation, &expectedSelectedItem]()
    {
        return m_selectionChangeGeneration != generation || SelectedItem() != expectedSelectedItem;
    };

    auto const clearActiveIndicator = [this]()
    {
        if (m_activeIndicator.get())
        {
            m_lastSelectedItemPendingAnimationInTopNav.set(nullptr);
            AnimateSelectionChanged(nullptr);
        }
    };

    // Re-resolve the item before indexing m_attachedData in case a prior callback mutated MenuItemsSource.
    selectedOverflowItemIndex = m_topDataProvider.IndexOf(itemBeingMoved);
    if (ownershipLost() || selectedOverflowItemIndex == s_itemNotFound || m_topDataProvider.IsItemInPrimaryList(selectedOverflowItemIndex))
    {
        return;
    }

    const auto actualWidth = GetTopNavigationViewActualWidth();
    bool needInvalidMeasure = !m_topDataProvider.IsValidWidthForItem(selectedOverflowItemIndex) || actualWidth <= 0.f;

    if (!needInvalidMeasure)
    {
        float desiredWidth = 0.0f;
        {
            const bool prevMeasureInProgress = m_isTopNavMeasureInProgress;
            m_isTopNavMeasureInProgress = true;
            auto restoreMeasureInProgress = gsl::finally([this, prevMeasureInProgress]()
            {
                m_isTopNavMeasureInProgress = prevMeasureInProgress;
            });
            desiredWidth = MeasureTopNavigationViewDesiredWidth(LayoutUtils::c_infSize);
        }
        // This assert triggers on the InfoBadge page, however it seems to recover fine, disabling the assert for now.
        // Github issue: https://github.com/microsoft/microsoft-ui-xaml/issues/5771
        // MUX_ASSERT(desiredWidth <= actualWidth);

        // Measure can run app callbacks (ElementPrepared/x:Bind) that mutate SelectedItem or MenuItems;
        // abort promotion before moving items or queuing the selection indicator if ownership changed.
        if (ownershipLost())
        {
            return;
        }

        selectedOverflowItemIndex = m_topDataProvider.IndexOf(itemBeingMoved);
        if (ownershipLost() || selectedOverflowItemIndex == s_itemNotFound || m_topDataProvider.IsItemInPrimaryList(selectedOverflowItemIndex))
        {
            return;
        }

        if (!m_topDataProvider.IsValidWidthForItem(selectedOverflowItemIndex))
        {
            needInvalidMeasure = true;
        }
        else
        {
            const auto dataGeneration = m_topDataProviderChangeGeneration;
            const auto selectedOverflowItemWidth = m_topDataProvider.GetWidthForItem(selectedOverflowItemIndex);
            const auto widthAtLeastToBeRemoved = desiredWidth + selectedOverflowItemWidth - actualWidth;

            // calculate items to be removed from primary because a overflow item is selected.
            // SelectedItem is assumed to be removed from primary first, then added it back if it should not be removed
            auto itemsToBeRemoved = FindMovableItemsToBeRemovedFromPrimaryList(widthAtLeastToBeRemoved, { } /*excludeItems*/);

            // calculate the size to be removed
            const auto toBeRemovedItemWidth = m_topDataProvider.CalculateWidthForItems(itemsToBeRemoved);

            const auto widthAvailableToRecover = toBeRemovedItemWidth - widthAtLeastToBeRemoved;
            auto itemsToBeAdded = FindMovableItemsRecoverToPrimaryList(widthAvailableToRecover, { selectedOverflowItemIndex }/*includeItems*/);

            CollectionHelper::unique_push_back(itemsToBeAdded, selectedOverflowItemIndex);

            if (m_topDataProvider.HasInvalidWidth(itemsToBeAdded))
            {
                needInvalidMeasure = true;
            }
            else
            {
                if (m_activeIndicator.get() && !itemsToBeRemoved.empty())
                {
                    const int previousTopLevelIndex = previousSelectedItem ? GetTopLevelIndexForItem(previousSelectedItem) : s_itemNotFound;
                    if (ownershipLost())
                    {
                        return;
                    }
                    if (m_topDataProviderChangeGeneration != dataGeneration)
                    {
                        needInvalidMeasure = true;
                    }
                    else if (previousTopLevelIndex == s_itemNotFound ||
                        std::find(itemsToBeRemoved.begin(), itemsToBeRemoved.end(), previousTopLevelIndex) != itemsToBeRemoved.end())
                    {
                        // Hide the active indicator before deferring animation if its owner is moving into overflow
                        // or cannot be resolved (for example after deferred promotion or deselection of a data-bound child).
                        clearActiveIndicator();
                        if (ownershipLost())
                        {
                            return;
                        }
                        if (m_topDataProviderChangeGeneration != dataGeneration)
                        {
                            needInvalidMeasure = true;
                        }
                    }
                }

                if (!needInvalidMeasure)
                {
                    // Keep track of the item being moved in order to know where to animate selection indicator
                    m_lastSelectedItemPendingAnimationInTopNav.set(itemBeingMoved);

                    // Removing an item raises ElementClearing, where a handler can select another item. If that item is in overflow, its
                    // own promotion is already queued. If it is in primary it can be next in itemsToBeRemoved, so stop and undo.
                    auto const isCanceled = [this, &ownershipLost]()
                    {
                        return ownershipLost() && !m_pendingDeferredOverflowPromotionItem;
                    };

                    // Exchange items between Primary and Overflow
                    {
                        m_topDataProvider.MoveItemsToPrimaryList(itemsToBeAdded);
                        for (const auto index : itemsToBeRemoved)
                        {
                            if (isCanceled())
                            {
                                break;
                            }
                            m_topDataProvider.MoveItemsOutOfPrimaryList({ index });
                        }
                    }

                    if (isCanceled())
                    {
                        // The removals made room for an item that is no longer selected. The caller invalidates measure, which
                        // makes room again and keeps the new SelectedItem in primary.
                        m_topDataProvider.MoveItemsToPrimaryList(itemsToBeRemoved);
                        return;
                    }

                    if (NeedRearrangeOfTopElementsAfterOverflowSelectionChanged(selectedOverflowItemIndex))
                    {
                        needInvalidMeasure = true;
                    }
                }
            }
        }
    }

    // TODO: Verify that this is no longer needed and delete
    if (needInvalidMeasure)
    {
        // Full re-layout may evict the previous item into overflow; clear its indicator before deferring to OnLayoutUpdated.
        clearActiveIndicator();
        if (ownershipLost())
        {
            return;
        }
        m_lastSelectedItemPendingAnimationInTopNav.set(itemBeingMoved);

        // not all items have known width, need to redo the layout
        m_topDataProvider.MoveAllItemsToPrimaryList();
    }
}

void NavigationView::SelectOverflowItem(winrt::IInspectable const& item, winrt::IndexPath const& ip)
{

    auto const itemBeingMoved = [item, ip, this]() -> winrt::IInspectable
    {
        if (ip.GetSize() > 2)
        {
            // Resolve the top-level ancestor from the source: the primary/overflow split can change while the flyout closes.
            auto const topLevelIndex = ip.GetAt(1);
            if (topLevelIndex >= 0 && topLevelIndex < m_topDataProvider.Size())
            {
                return m_topDataProvider.GetAt(topLevelIndex);
            }
            return nullptr;
        }
        return item;
    }();

    // Calculate selected overflow item size.
    auto selectedOverflowItemIndex = itemBeingMoved ? m_topDataProvider.IndexOf(itemBeingMoved) : s_itemNotFound;
    if (selectedOverflowItemIndex == s_itemNotFound)
    {
        // The item left the source while it was being selected; there is nothing to promote.
        return;
    }
    if (m_topDataProvider.IsItemInPrimaryList(selectedOverflowItemIndex))
    {
        // The item is no longer in the overflow (e.g. a source change moved every item back to the primary list).
        SetSelectedItemAndExpectItemInvokeWhenSelectionChangedIfNotInvokedFromAPI(item);
        return;
    }

    const auto generation = m_selectionChangeGeneration;
    auto const previousSelectedItem = SelectedItem();
    PromoteOverflowItemToPrimary(itemBeingMoved, selectedOverflowItemIndex, previousSelectedItem);
    if (m_selectionChangeGeneration != generation || SelectedItem() != previousSelectedItem)
    {
        InvalidateTopNavPrimaryLayout();
        return;
    }
    SetSelectedItemAndExpectItemInvokeWhenSelectionChangedIfNotInvokedFromAPI(item);
    InvalidateTopNavPrimaryLayout();
}

bool NavigationView::NeedRearrangeOfTopElementsAfterOverflowSelectionChanged(int selectedOriginalIndex)
{
    bool needRearrange = false;

    const auto primaryList = m_topDataProvider.GetPrimaryItems();
    const auto primaryListSize = primaryList.Size();
    const auto indexInPrimary = m_topDataProvider.ConvertOriginalIndexToIndex(selectedOriginalIndex);
    // We need to verify that through various overflow selection combinations, the primary
    // items have not been put into a state of non-logical item layout (aka not in proper sequence).
    // To verify this, if the newly selected item has items following it in the primary items:
    // - we verify that they are meant to follow the selected item as specified in the original order
    // - we verify that the preceding item is meant to directly precede the selected item in the original order
    // If these two conditions are not met, we move all items to the primary list and trigger a re-arrangement of the items.
    if (indexInPrimary < static_cast<int>(primaryListSize - 1))
    {
        auto nextIndexInPrimary = indexInPrimary + 1;
        auto nextIndexInOriginal = selectedOriginalIndex + 1;
        const auto prevIndexInOriginal = selectedOriginalIndex - 1;

        // Check whether item preceding the selected is not directly preceding
        // in the original.
        if (indexInPrimary > 0)
        {
            std::vector<int> prevIndexInVector;
            prevIndexInVector.push_back(nextIndexInPrimary - 1);
            auto prevOriginalIndexOfPrevPrimaryItem = m_topDataProvider.ConvertPrimaryIndexToIndex(prevIndexInVector);
            if (prevOriginalIndexOfPrevPrimaryItem.at(0) != prevIndexInOriginal)
            {
                needRearrange = true;
            }
        }


        // Check whether items following the selected item are out of order
        while (!needRearrange && nextIndexInPrimary < static_cast<int>(primaryListSize))
        {
            std::vector<int> nextIndexInVector;
            nextIndexInVector.push_back(nextIndexInPrimary);
            auto originalIndex = m_topDataProvider.ConvertPrimaryIndexToIndex(nextIndexInVector);
            if (nextIndexInOriginal != originalIndex.at(0))
            {
                needRearrange = true;
                break;
            }
            nextIndexInPrimary++;
            nextIndexInOriginal++;
        }
    }

    return needRearrange;
}

void NavigationView::ShrinkTopNavigationSize(float desiredWidth, winrt::Size const& availableSize)
{
    UpdateTopNavigationWidthCache();

    const auto selectedItemIndex = GetSelectedItemIndex();

    const auto possibleWidthForPrimaryList = MeasureTopNavMenuItemsHostDesiredWidth(LayoutUtils::c_infSize) - (desiredWidth - availableSize.Width);
    if (possibleWidthForPrimaryList >= 0)
    {
        // Remove all items which is not visible except first item and selected item.
        auto itemToBeRemoved = FindMovableItemsBeyondAvailableWidth(possibleWidthForPrimaryList);
        // should keep at least one item in primary
        KeepAtLeastOneItemInPrimaryList(itemToBeRemoved, true/*shouldKeepFirst*/);
        m_topDataProvider.MoveItemsOutOfPrimaryList(itemToBeRemoved);
    }

    // measure again to make sure SelectedItem is realized
    desiredWidth = MeasureTopNavigationViewDesiredWidth(LayoutUtils::c_infSize);

    const auto widthAtLeastToBeRemoved = desiredWidth - availableSize.Width;
    if (widthAtLeastToBeRemoved > 0)
    {
        auto itemToBeRemoved = FindMovableItemsToBeRemovedFromPrimaryList(widthAtLeastToBeRemoved, { selectedItemIndex });

        // At least one item is kept on primary list
        KeepAtLeastOneItemInPrimaryList(itemToBeRemoved, false/*shouldKeepFirst*/);

        // There should be no item is virtualized in this step
        MUX_ASSERT(!m_topDataProvider.HasInvalidWidth(itemToBeRemoved));
        m_topDataProvider.MoveItemsOutOfPrimaryList(itemToBeRemoved);
    }
}

std::vector<int> NavigationView::FindMovableItemsRecoverToPrimaryList(float availableWidth, std::vector<int> const& includeItems)
{
    std::vector<int> toBeMoved;

    const auto size = m_topDataProvider.Size();

    // Included Items take high priority, all of them are included in recovery list
    for (const auto index : includeItems)
    {
        const auto width = m_topDataProvider.GetWidthForItem(index);
        toBeMoved.push_back(index);
        availableWidth -= width;
    }

    int i = 0;
    while (i < size && availableWidth > 0)
    {
        if (!m_topDataProvider.IsItemInPrimaryList(i) && !CollectionHelper::contains(includeItems, i))
        {
            const auto width = m_topDataProvider.GetWidthForItem(i);
            if (availableWidth >= width)
            {
                toBeMoved.push_back(i);
                availableWidth -= width;
            }
            else
            {
                break;
            }
        }
        i++;
    }
    // Keep at one item is not in primary list. Two possible reason:
    //  1, Most likely it's caused by m_topNavigationRecoveryGracePeriod
    //  2, virtualization and it doesn't have cached width
    if (i == size && !toBeMoved.empty())
    {
        toBeMoved.pop_back();
    }
    return toBeMoved;
}

std::vector<int> NavigationView::FindMovableItemsToBeRemovedFromPrimaryList(float widthAtLeastToBeRemoved, std::vector<int> const& excludeItems)
{
    std::vector<int> toBeMoved;

    int i = m_topDataProvider.Size() - 1;
    while (i >= 0 && widthAtLeastToBeRemoved > 0)
    {
        if (m_topDataProvider.IsItemInPrimaryList(i))
        {
            if (!CollectionHelper::contains(excludeItems, i))
            {
                const auto width = m_topDataProvider.GetWidthForItem(i);
                toBeMoved.push_back(i);
                widthAtLeastToBeRemoved -= width;
            }
        }
        i--;
    }

    return toBeMoved;
}

std::vector<int> NavigationView::FindMovableItemsBeyondAvailableWidth(float availableWidth)
{
    std::vector<int> toBeMoved;
    if (auto ir = m_topNavRepeater.get())
    {
        const int selectedOriginalIndex = GetSelectedItemIndex();
        const int selectedItemIndexInPrimary =
            (selectedOriginalIndex != s_itemNotFound && m_topDataProvider.IsItemInPrimaryList(selectedOriginalIndex))
                ? m_topDataProvider.ConvertOriginalIndexToIndex(selectedOriginalIndex)
                : s_itemNotFound;
        const int size = m_topDataProvider.GetPrimaryListSize();

        float requiredWidth = 0;

        for (int i = 0; i < size; i++)
        {
            if (i != selectedItemIndexInPrimary)
            {
                bool shouldMove = true;
                if (requiredWidth <= availableWidth)
                {
                    const auto container = ir.TryGetElement(i);
                    if (container)
                    {
                        if (const auto containerAsUIElement = container.try_as<winrt::UIElement>())
                        {
                            const auto width = containerAsUIElement.DesiredSize().Width;
                            requiredWidth += width;
                            shouldMove = requiredWidth > availableWidth;
                        }
                    }
                    else
                    {
                        // item is virtualized but not realized.
                    }
                }

                if (shouldMove)
                {
                    toBeMoved.push_back(i);
                }
            }
        }
    }

    return m_topDataProvider.ConvertPrimaryIndexToIndex(toBeMoved);
}

void NavigationView::KeepAtLeastOneItemInPrimaryList(std::vector<int>& itemInPrimaryToBeRemoved, bool shouldKeepFirst)
{
    if (!itemInPrimaryToBeRemoved.empty() && static_cast<int>(itemInPrimaryToBeRemoved.size()) == m_topDataProvider.GetPrimaryListSize())
    {
        if (shouldKeepFirst)
        {
            itemInPrimaryToBeRemoved.erase(itemInPrimaryToBeRemoved.begin());
        }
        else
        {
            itemInPrimaryToBeRemoved.pop_back();
        }
    }
}

int NavigationView::GetTopLevelIndexFromIndexPath(winrt::IndexPath const& ip)
{
    // Paths of length 2 are already handled by IndexOf (or belong to footer/outside-menu items);
    // only hierarchical descendants (length > 2) in the main menu map to a top-level ancestor here.
    if (ip && ip.GetSize() > 2 && ip.GetAt(0) == c_mainMenuBlockIndex)
    {
        const int topLevelIndex = ip.GetAt(1);
        if (topLevelIndex >= 0 && topLevelIndex < m_topDataProvider.Size())
        {
            return topLevelIndex;
        }
    }
    return s_itemNotFound;
}

int NavigationView::GetTopLevelIndexForItem(winrt::IInspectable const& item)
{
    if (!item)
    {
        return s_itemNotFound;
    }

    if (m_selectionModel && winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(item))
    {
        auto const selectedIndex = m_selectionModel.SelectedIndex();
        if (selectedIndex && selectedIndex.GetSize() > 0 && selectedIndex.GetAt(0) == c_footerMenuBlockIndex)
        {
            return s_itemNotFound;
        }
    }

    const int index = m_topDataProvider.IndexOf(item);
    if (index != s_itemNotFound)
    {
        return index;
    }

    if (auto const nvib = item.try_as<winrt::NavigationViewItemBase>())
    {
        const int topLevelIndex = GetTopLevelIndexFromIndexPath(GetIndexPathForContainer(nvib));
        if (topLevelIndex != s_itemNotFound)
        {
            return topLevelIndex;
        }
    }

    if (m_selectionModel && winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(item))
    {
        return GetTopLevelIndexFromIndexPath(m_selectionModel.SelectedIndex());
    }

    return s_itemNotFound;
}

int NavigationView::GetSelectedItemIndex()
{
    auto const selectedItem = SelectedItem();
    if (!selectedItem)
    {
        return s_itemNotFound;
    }

    const int index = m_topDataProvider.IndexOf(selectedItem);
    if (index != s_itemNotFound)
    {
        return index;
    }

    // Avoid tree walks during per-measure layout; read the original top-level index from the selection model.
    if (m_selectionModel && winrt::get_self<SelectionModel>(m_selectionModel)->IsSelectedItem(selectedItem))
    {
        return GetTopLevelIndexFromIndexPath(m_selectionModel.SelectedIndex());
    }

    return s_itemNotFound;
}

double NavigationView::GetPaneToggleButtonWidth()
{
    return unbox_value<double>(SharedHelpers::FindInApplicationResources(L"PaneToggleButtonWidth", box_value(c_paneToggleButtonWidth)));
}

double NavigationView::GetPaneToggleButtonHeight()
{
    return unbox_value<double>(SharedHelpers::FindInApplicationResources(L"PaneToggleButtonHeight", box_value(c_paneToggleButtonHeight)));
}

void NavigationView::UpdateTopNavigationWidthCache()
{
    const int size = m_topDataProvider.GetPrimaryListSize();
    if (auto&& ir = m_topNavRepeater.get())
    {
        for (int i = 0; i < size; i++)
        {
            if (const auto container = ir.TryGetElement(i))
            {
                if (const auto containerAsUIElement = container.try_as<winrt::UIElement>())
                {
                    const auto width = containerAsUIElement.DesiredSize().Width;
                    m_topDataProvider.UpdateWidthForPrimaryItem(i, width);
                }
            }
            else
            {
                break;
            }
        }
    }
}

bool NavigationView::IsTopNavigationView()
{
    return PaneDisplayMode() == winrt::NavigationViewPaneDisplayMode::Top;
}

bool NavigationView::IsTopPrimaryListVisible()
{
    return m_topNavRepeater && (TemplateSettings().TopPaneVisibility() == winrt::Visibility::Visible);
}

void NavigationView::CoerceToGreaterThanZero(double& value)
{
    // Property coercion for OpenPaneLength, CompactPaneLength, CompactModeThresholdWidth, ExpandedModeThresholdWidth
    value = std::max(value, 0.0);
}

void NavigationView::OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    winrt::IDependencyProperty property = args.Property();

    if (property == s_IsPaneOpenProperty)
    {
        OnIsPaneOpenChanged();
        UpdateVisualStateForDisplayModeGroup(DisplayMode());
    }
    else if (property == s_CompactModeThresholdWidthProperty ||
        property == s_ExpandedModeThresholdWidthProperty)
    {
        UpdateAdaptiveLayout(ActualWidth());
        UpdateBackAndCloseButtonsVisibility();
    }
    else if (property == s_AlwaysShowHeaderProperty || property == s_HeaderProperty)
    {
        UpdateHeaderVisibility();
    }
    else if (property == s_SelectedItemProperty)
    {
        OnSelectedItemPropertyChanged(args);
    }
    else if (property == s_PaneTitleProperty)
    {
        UpdatePaneTitleFrameworkElementParents();
        UpdateBackAndCloseButtonsVisibility();
        UpdatePaneToggleSize();
    }
    else if (property == s_IsBackButtonVisibleProperty)
    {
        UpdateBackAndCloseButtonsVisibility();
        UpdateAdaptiveLayout(ActualWidth());
        if (IsTopNavigationView())
        {
            InvalidateTopNavPrimaryLayout();
        }

        if (g_IsTelemetryProviderEnabled && IsBackButtonVisible() == winrt::NavigationViewBackButtonVisible::Collapsed)
        {
            //  Explicitly disabling BackUI on NavigationView
            [[gsl::suppress(con.4)]] TraceLoggingWrite(
                g_hTelemetryProvider,
                "NavigationView_DisableBackUI",
                TraceLoggingDescription("Developer explicitly disables the BackUI on NavigationView"));
        }
        // Enabling back button shifts grid instead of resizing, so let's update the layout.
        if (const auto& backButton = m_backButton.get())
        {
            backButton.UpdateLayout();
        }
        UpdatePaneLayout();
    }
    else if (property == s_MenuItemsSourceProperty)
    {
        UpdateRepeaterItemsSource(true /*forceSelectionModelUpdate*/);
    }
    else if (property == s_MenuItemsProperty)
    {
        UpdateRepeaterItemsSource(true /*forceSelectionModelUpdate*/);
    }
    else if (property == s_FooterMenuItemsSourceProperty)
    {
        UpdateFooterRepeaterItemsSource(true /*sourceCollectionReset*/, true /*sourceCollectionChanged*/);
    }
    else if (property == s_FooterMenuItemsProperty)
    {
        UpdateFooterRepeaterItemsSource(true /*sourceCollectionReset*/, true /*sourceCollectionChanged*/);
    }
    else if (property == s_PaneDisplayModeProperty)
    {
        // m_wasForceClosed is set to true because ToggleButton is clicked and Pane is closed.
        // When PaneDisplayMode is changed, reset the force flag to make the Pane can be opened automatically again.
        // Before the template is first applied, the flag can only have come from the app setting IsPaneOpen=false
        // (e.g. in XAML ahead of PaneDisplayMode), so keep it to honor that initial state. Re-templating still resets it.
        if (m_templateAppliedOnce)
        {
            m_wasForceClosed = false;
        }

        UpdatePaneToggleButtonVisibility();
        UpdatePaneDisplayMode(auto_unbox(args.OldValue()), auto_unbox(args.NewValue()));
        UpdatePaneTitleFrameworkElementParents();
        UpdatePaneVisibility();
        UpdateVisualState();
        UpdatePaneButtonsWidths();
        UpdateBackAndCloseButtonsVisibility();
    }
    else if (property == s_IsPaneVisibleProperty)
    {
        UpdatePaneVisibility();
        UpdateVisualStateForDisplayModeGroup(DisplayMode());

        // When NavView is in expaneded mode with fixed window size, setting IsPaneVisible to false doesn't closes the pane
        // We manually close/open it for this case
        if (!IsPaneVisible() && IsPaneOpen())
        {
            ClosePane();
        }

        if (IsPaneVisible() && DisplayMode() == winrt::NavigationViewDisplayMode::Expanded && !IsPaneOpen())
        {
            OpenPane();
        }
    }
    else if (property == s_OverflowLabelModeProperty)
    {
        if (m_appliedTemplate)
        {
            UpdateVisualStateForOverflowButton();
            InvalidateTopNavPrimaryLayout();
        }
    }
    else if (property == s_AutoSuggestBoxProperty)
    {
        InvalidateTopNavPrimaryLayout();
        if (args.OldValue())
        {
            m_autoSuggestBoxQuerySubmittedRevoker.revoke();
        }
        if (const auto newAutoSuggestBox = args.NewValue().try_as<winrt::AutoSuggestBox>())
        {
            m_autoSuggestBoxQuerySubmittedRevoker = newAutoSuggestBox.QuerySubmitted(winrt::auto_revoke, {this, &NavigationView::OnAutoSuggestBoxQuerySubmitted });
        }
        UpdateVisualState(false);
    }
    else if (property == s_SelectionFollowsFocusProperty)
    {
        UpdateSingleSelectionFollowsFocusTemplateSetting();
    }
    else if (property == s_IsPaneToggleButtonVisibleProperty)
    {
        UpdatePaneTitleFrameworkElementParents();
        UpdateBackAndCloseButtonsVisibility();
        UpdatePaneToggleButtonVisibility();
        UpdateTitleBarPadding();
        UpdateVisualState();
    }
    else if (property == s_IsSettingsVisibleProperty)
    {
        UpdateFooterRepeaterItemsSource(false /*sourceCollectionReset*/, true /*sourceCollectionChanged*/);
    }
    else if (property == s_CompactPaneLengthProperty)
    {
        // Update pane-button-grid width when pane is closed and we are not in minimal
        UpdatePaneButtonsWidths();
    }
    else if (property == s_IsTitleBarAutoPaddingEnabledProperty)
    {
        UpdateTitleBarPadding();
    }
    else if (property == s_MenuItemTemplateProperty ||
        property == s_MenuItemTemplateSelectorProperty)
    {
        SyncItemTemplates();
    }
    else if (property == s_PaneFooterProperty)
    {
        UpdatePaneLayout();
    }
    else if (property == s_OpenPaneLengthProperty)
    {
        UpdateOpenPaneLength(ActualWidth());
    }
}

void NavigationView::UpdateNavigationViewItemsFactory()
{
    winrt::IInspectable newItemTemplate = MenuItemTemplate();
    if (!newItemTemplate)
    {
        newItemTemplate = MenuItemTemplateSelector();
    }
    m_navigationViewItemsFactory->UserElementFactory(newItemTemplate);
}

void NavigationView::SyncItemTemplates()
{
    UpdateNavigationViewItemsFactory();
}

void NavigationView::OnRepeaterLoaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    if (auto item = SelectedItem())
    {
        if (auto navViewItem = NavigationViewItemOrSettingsContentFromData(item))
        {
            navViewItem.IsSelected(true);
        }

        // Make sure the SelectionModel m_selectionModel and actual selection are in sync. An item may have been selected
        // while the ItemsRepeater was still unloaded. Thus m_selectionModel still does not know about that selection.
        UpdateSelectionModelSelectionForSelectedItem(item);
        AnimateSelectionChangedToSelectedItem();
    }
}

// If app is .net app, the lifetime of NavigationView maybe depends on garbage collection.
// Unlike other revoker, TitleBar is in global space and we need to stop receiving changed event when it's unloaded.
// So we do hook it in Loaded and Unhook it in Unloaded
void NavigationView::OnUnloaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    m_titleBarMetricsChangedRevoker.revoke();
    m_titleBarIsVisibleChangedRevoker.revoke();
}

void NavigationView::OnLoaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    if (m_updateVisualStateForDisplayModeFromOnLoaded)
    {
        m_updateVisualStateForDisplayModeFromOnLoaded = false;
        UpdateVisualStateForDisplayModeGroup(DisplayMode());
    }

    if (auto coreTitleBar = m_coreTitleBar.get())
    {
        m_titleBarMetricsChangedRevoker = coreTitleBar.LayoutMetricsChanged(winrt::auto_revoke, { this, &NavigationView::OnTitleBarMetricsChanged });
        m_titleBarIsVisibleChangedRevoker = coreTitleBar.IsVisibleChanged(winrt::auto_revoke, { this, &NavigationView::OnTitleBarIsVisibleChanged });
    }
    // Update pane buttons now since we the CompactPaneLength is actually known now.
    UpdatePaneButtonsWidths();
}

void NavigationView::OnIsPaneOpenChanged()
{
    const auto isPaneOpen = IsPaneOpen();
    if (isPaneOpen && m_wasForceClosed)
    {
        m_wasForceClosed = false; // remove the pane open flag since Pane is opened.
    }
    else if (!m_isOpenPaneForInteraction && !isPaneOpen)
    {
        if (const auto splitView = m_rootSplitView.get())
        {
            // splitview.IsPaneOpen and nav.IsPaneOpen is two way binding. If nav.IsPaneOpen=false and splitView.IsPaneOpen=true,
            // then the pane has been closed by API and we treat it as a forced close.
            // If, however, splitView.IsPaneOpen=false, then nav.IsPaneOpen is just following the SplitView here and the pane
            // was closed, for example, due to app window resizing. We don't set the force flag in this situation.
            m_wasForceClosed = splitView.IsPaneOpen();

            // A close that originates from the SplitView itself (splitView.IsPaneOpen() is already false when
            // NavigationView's IsPaneOpen follows) is a light-dismiss gesture - the user pressed Esc or clicked
            // outside the open pane. Announce it for screen readers so it matches the pane toggle button path.
            // Resize/adaptive-layout closes go through ClosePane(), which sets m_isOpenPaneForInteraction and so
            // never reach this branch, and requiring the pane to have been open previously guards against
            // announcing a non-open initial state, so this does not reintroduce resize noise or spurious
            // startup announcements.
            if (!m_wasForceClosed && m_previousIsPaneOpen)
            {
                AnnouncePaneOpenStateChange();
            }
        }
        else
        {
            // If there is no SplitView (for example it hasn't been loaded yet) then nav.IsPaneOpen was set directly
            // so we treat it as a closed force.
            m_wasForceClosed = true;
        }
    }

    SetPaneToggleButtonAutomationName();
    UpdatePaneTabFocusNavigation();
    UpdateSettingsItemToolTip();
    UpdatePaneTitleFrameworkElementParents();
    UpdatePaneOverlayGroup();
    UpdatePaneButtonsWidths();

    if (auto splitView = m_rootSplitView.get())
    {
        if (IsPaneOpen())
        {
            SetDropShadow();
        }
        else
        {
            UnsetDropShadow();
        }
    }

    // Track the pane state so the light-dismiss (Esc/outside-click) announcement above only fires on a
    // genuine open -> closed transition, never on a non-open initial state.
    m_previousIsPaneOpen = isPaneOpen;
}

void NavigationView::UpdatePaneToggleButtonVisibility()
{
    const auto visible = IsPaneToggleButtonVisible() && !IsTopNavigationView();
    GetTemplateSettings()->PaneToggleButtonVisibility(Util::VisibilityFromBool(visible));
}

void NavigationView::UpdatePaneDisplayMode()
{
    if (!m_appliedTemplate)
    {
        return;
    }
    if (!IsTopNavigationView())
    {
        UpdateAdaptiveLayout(ActualWidth(), true /*forceSetDisplayMode*/);

        SwapPaneHeaderContent(m_leftNavPaneHeaderContentBorder, m_paneHeaderOnTopPane, L"PaneHeader");
        SwapPaneHeaderContent(m_leftNavPaneCustomContentBorder, m_paneCustomContentOnTopPane, L"PaneCustomContent");
        SwapPaneHeaderContent(m_leftNavFooterContentBorder, m_paneFooterOnTopPane, L"PaneFooter");

        CreateAndHookEventsToSettings();

        if (auto paneToggleButton = m_paneToggleButton.get())
        {
            KeyTipTarget(paneToggleButton);
        }
    }
    else
    {
        ClosePane();
        SetDisplayMode(winrt::NavigationViewDisplayMode::Minimal, true);

        SwapPaneHeaderContent(m_paneHeaderOnTopPane, m_leftNavPaneHeaderContentBorder, L"PaneHeader");
        SwapPaneHeaderContent(m_paneCustomContentOnTopPane, m_leftNavPaneCustomContentBorder, L"PaneCustomContent");
        SwapPaneHeaderContent(m_paneFooterOnTopPane, m_leftNavFooterContentBorder, L"PaneFooter");

        CreateAndHookEventsToSettings();

        if (auto topNavOverflowButton = m_topNavOverflowButton.get())
        {
            KeyTipTarget(topNavOverflowButton);
        }
    }

    UpdateContentBindingsForPaneDisplayMode();
    UpdateRepeaterItemsSource(false /*forceSelectionModelUpdate*/);
    UpdateFooterRepeaterItemsSource(false /*sourceCollectionReset*/, false /*sourceCollectionChanged*/);
    if (auto selectedItem = SelectedItem())
    {
        m_OrientationChangedPendingAnimation = true;

        // OnLayoutUpdated plays the pending animation, but it's only hooked in MeasureOverride and unhooks itself after one call.
        // A synchronous layout pass above (e.g. the footer repeater's UpdateLayout() when switching to a left mode) can already
        // have raised LayoutUpdated before this flag was set. Hook it again so the indicator is restored after the next layout pass.
        m_layoutUpdatedToken.revoke();
        m_layoutUpdatedToken = LayoutUpdated(winrt::auto_revoke, { this, &NavigationView::OnLayoutUpdated });
    }
}

void NavigationView::UpdatePaneDisplayMode(winrt::NavigationViewPaneDisplayMode oldDisplayMode, winrt::NavigationViewPaneDisplayMode newDisplayMode)
{
    if (!m_appliedTemplate)
    {
        return;
    }

    UpdatePaneDisplayMode();

    // For better user experience, We help customer to Open/Close Pane automatically when we switch between LeftMinimal <-> Left.
    // From other navigation PaneDisplayMode to LeftMinimal, we expect pane is closed.
    // From LeftMinimal to Left, it is expected the pane is open. For other configurations, this seems counterintuitive.
    // See #1702 and #1787
    if (!IsTopNavigationView())
    {
        // In rare cases it is possible to end up in a state where two calls to OnPropertyChanged for PaneDisplayMode can end up on the stack
        // Calls above to UpdatePaneDisplayMode() can result in further property updates.
        // As a result of this reentrancy, we can end up with an incorrect result for IsPaneOpen as the later OnPropertyChanged for PaneDisplayMode
        // will complete during the OnPropertyChanged of the earlier one.
        // To avoid this, we only call OpenPane()/ClosePane() if PaneDisplayMode has not changed.
        if (newDisplayMode == PaneDisplayMode())
        {
            if (IsPaneOpen())
            {
                if (newDisplayMode == winrt::NavigationViewPaneDisplayMode::LeftMinimal)
                {
                    ClosePane();
                }
            }
            else
            {
                if (oldDisplayMode == winrt::NavigationViewPaneDisplayMode::LeftMinimal
                    && newDisplayMode == winrt::NavigationViewPaneDisplayMode::Left)
                {
                    OpenPane();
                }
            }
        }

    }
}

void NavigationView::UpdatePaneVisibility()
{
    auto templateSettings = GetTemplateSettings();
    if (IsPaneVisible())
    {
        if (IsTopNavigationView())
        {
            templateSettings->LeftPaneVisibility(winrt::Visibility::Collapsed);
            templateSettings->TopPaneVisibility(winrt::Visibility::Visible);
        }
        else
        {
            templateSettings->TopPaneVisibility(winrt::Visibility::Collapsed);
            templateSettings->LeftPaneVisibility(winrt::Visibility::Visible);
        }

        winrt::VisualStateManager::GoToState(*this, L"PaneVisible", false /*useTransitions*/);
    }
    else
    {
        templateSettings->TopPaneVisibility(winrt::Visibility::Collapsed);
        templateSettings->LeftPaneVisibility(winrt::Visibility::Collapsed);

        winrt::VisualStateManager::GoToState(*this, L"PaneCollapsed", false /*useTransitions*/);
    }
}

void NavigationView::SwapPaneHeaderContent(tracker_ref<winrt::ContentControl> newParentTrackRef, tracker_ref<winrt::ContentControl> oldParentTrackRef, winrt::hstring const& propertyPathName)
{
    if (auto newParent = newParentTrackRef.get())
    {
        if (auto oldParent = oldParentTrackRef.get())
        {
            oldParent.ClearValue(winrt::ContentControl::ContentProperty());
        }

        SharedHelpers::SetBinding(propertyPathName, newParent, winrt::ContentControl::ContentProperty());
    }
}

void NavigationView::UpdateContentBindingsForPaneDisplayMode()
{
    winrt::UIElement autoSuggestBoxContentControl = nullptr;
    winrt::UIElement notControl = nullptr;
    if (!IsTopNavigationView())
    {
        autoSuggestBoxContentControl = m_leftNavPaneAutoSuggestBoxPresenter.get();
        notControl = m_topNavPaneAutoSuggestBoxPresenter.get();
    }
    else
    {
        autoSuggestBoxContentControl = m_topNavPaneAutoSuggestBoxPresenter.get();
        notControl = m_leftNavPaneAutoSuggestBoxPresenter.get();
    }

    if (autoSuggestBoxContentControl)
    {
        if (notControl)
        {
            notControl.ClearValue(winrt::ContentControl::ContentProperty());
        }

        SharedHelpers::SetBinding(L"AutoSuggestBox", autoSuggestBoxContentControl, winrt::ContentControl::ContentProperty());
    }
}

void NavigationView::UpdateHeaderVisibility()
{
    if (!m_appliedTemplate)
    {
        return;
    }

    UpdateHeaderVisibility(DisplayMode());
}

void NavigationView::UpdateHeaderVisibility(winrt::NavigationViewDisplayMode displayMode)
{
    // Ignore AlwaysShowHeader property in case DisplayMode is Minimal and it's not Top NavigationView
    bool showHeader = Header() && (AlwaysShowHeader() || (!IsTopNavigationView() && displayMode == winrt::NavigationViewDisplayMode::Minimal));
    winrt::VisualStateManager::GoToState(*this, showHeader ? L"HeaderVisible" : L"HeaderCollapsed", false /*useTransitions*/);
}

void NavigationView::UpdatePaneTabFocusNavigation()
{
    if (!m_appliedTemplate)
    {
        return;
    }

    winrt::KeyboardNavigationMode mode = winrt::KeyboardNavigationMode::Local;

    if (auto splitView = m_rootSplitView.get())
    {
        // If the pane is open in an overlay (light-dismiss) mode, trap keyboard focus inside the pane
        if (IsPaneOpen() && (splitView.DisplayMode() == winrt::SplitViewDisplayMode::Overlay || splitView.DisplayMode() == winrt::SplitViewDisplayMode::CompactOverlay))
        {
            mode = winrt::KeyboardNavigationMode::Cycle;
        }
    }

    if (auto paneContentGrid = m_paneContentGrid.get())
    {
        paneContentGrid.TabFocusNavigation(mode);
    }
}

void NavigationView::UpdatePaneToggleSize()
{
    if (m_backButton)
    {
        if (auto splitView = m_rootSplitView.get())
        {
            double width = GetTemplateSettings()->PaneToggleButtonWidth();
            double togglePaneButtonWidth = width;

            if (ShouldShowBackButton() && splitView.DisplayMode() == winrt::SplitViewDisplayMode::Overlay)
            {
                double backButtonWidth = c_backButtonWidth;
                if (auto backButton = m_backButton.get())
                {
                    backButtonWidth = backButton.Width();
                }

                width += backButtonWidth;
            }

            if (!m_isClosedCompact && PaneTitle().size() > 0)
            {
                if (splitView.DisplayMode() == winrt::SplitViewDisplayMode::Overlay && IsPaneOpen())
                {
                    width = m_OpenPaneLength;
                    togglePaneButtonWidth = m_OpenPaneLength - ((ShouldShowBackButton() || ShouldShowCloseButton()) ? c_backButtonWidth : 0);
                }
                else if (!(splitView.DisplayMode() == winrt::SplitViewDisplayMode::Overlay && !IsPaneOpen()))
                {
                    width = m_OpenPaneLength;
                    togglePaneButtonWidth = m_OpenPaneLength;
                }
            }

            if (auto toggleButton = m_paneToggleButton.get())
            {
                // OpenPaneLength can be smaller than the back/close button, and Width rejects negative values.
                toggleButton.Width(std::max(0.0, togglePaneButtonWidth));
            }
        }
    }
}

void NavigationView::UpdateBackAndCloseButtonsVisibility()
{
    if (!m_appliedTemplate)
    {
        return;
    }

    const auto shouldShowBackButton = ShouldShowBackButton();
    const auto backButtonVisibility = Util::VisibilityFromBool(shouldShowBackButton);
    const auto visualStateDisplayMode = GetVisualStateDisplayMode(DisplayMode());
    const bool useLeftPaddingForBackOrCloseButton =
        (visualStateDisplayMode == NavigationViewVisualStateDisplayMode::Minimal && !IsTopNavigationView()) ||
        visualStateDisplayMode == NavigationViewVisualStateDisplayMode::MinimalWithBackButton;
    double leftPaddingForBackOrCloseButton = 0.0;
    double paneHeaderPaddingForToggleButton = 0.0;
    double paneHeaderPaddingForCloseButton = 0.0;
    double paneHeaderContentBorderRowMinHeight = 0.0;

    GetTemplateSettings()->BackButtonVisibility(backButtonVisibility);

    if (m_paneToggleButton && IsPaneToggleButtonVisible())
    {
        paneHeaderContentBorderRowMinHeight = GetPaneToggleButtonHeight();
        paneHeaderPaddingForToggleButton = GetPaneToggleButtonWidth();

        if (useLeftPaddingForBackOrCloseButton)
        {
            leftPaddingForBackOrCloseButton = paneHeaderPaddingForToggleButton;
        }
    }

    if (auto backButton = m_backButton.get())
    {
        if (!m_topNavGrid)
        {
            backButton.Visibility(backButtonVisibility);
        }

        if (useLeftPaddingForBackOrCloseButton && backButtonVisibility == winrt::Visibility::Visible)
        {
            leftPaddingForBackOrCloseButton += backButton.Width();
        }
    }

    if (auto closeButton = m_closeButton.get())
    {
        const auto closeButtonVisibility = Util::VisibilityFromBool(ShouldShowCloseButton());

        closeButton.Visibility(closeButtonVisibility);

        if (closeButtonVisibility == winrt::Visibility::Visible)
        {
            paneHeaderContentBorderRowMinHeight = std::max(paneHeaderContentBorderRowMinHeight, closeButton.Height());

            if (useLeftPaddingForBackOrCloseButton)
            {
                paneHeaderPaddingForCloseButton = closeButton.Width();
                leftPaddingForBackOrCloseButton += paneHeaderPaddingForCloseButton;
            }
        }
    }

    if (useLeftPaddingForBackOrCloseButton && leftPaddingForBackOrCloseButton == 0.0)
    {
        // NavigationViewMinimalHeaderMargin has a negative left value that pulls the header back into the
        // first button slot. Keep that slot reserved when no buttons are shown, so the header isn't clipped.
        leftPaddingForBackOrCloseButton = GetPaneToggleButtonWidth();
    }

    if (auto contentLeftPadding = m_contentLeftPadding.get())
    {
        contentLeftPadding.Width(leftPaddingForBackOrCloseButton);
    }

    if (auto paneHeaderToggleButtonColumn = m_paneHeaderToggleButtonColumn.get())
    {
        // Account for the PaneToggleButton's width in the PaneHeader's placement.
        paneHeaderToggleButtonColumn.Width(winrt::GridLengthHelper::FromValueAndType(paneHeaderPaddingForToggleButton, winrt::GridUnitType::Pixel));
    }

    if (auto paneHeaderCloseButtonColumn = m_paneHeaderCloseButtonColumn.get())
    {
        // Account for the CloseButton's width in the PaneHeader's placement.
        paneHeaderCloseButtonColumn.Width(winrt::GridLengthHelper::FromValueAndType(paneHeaderPaddingForCloseButton, winrt::GridUnitType::Pixel));
    }

    if (auto paneHeaderContentBorderRow = m_paneHeaderContentBorderRow.get())
    {
        paneHeaderContentBorderRow.MinHeight(paneHeaderContentBorderRowMinHeight);
    }

    if (auto paneContentGridAsUIE = m_paneContentGrid.get())
    {
        if (auto paneContentGrid = paneContentGridAsUIE.try_as<winrt::Grid>())
        {
            auto rowDefs = paneContentGrid.RowDefinitions();

            if (rowDefs.Size() >= c_backButtonRowDefinition)
            {
                auto rowDef = rowDefs.GetAt(c_backButtonRowDefinition);

                int backButtonRowHeight = 0;
                if (!IsOverlay() && shouldShowBackButton)
                {
                    backButtonRowHeight = c_backButtonHeight;
                }
                else if (!m_backButton)
                {
                    // This row represented the height of the hamburger+margin before we had a back button
                    backButtonRowHeight = c_toggleButtonHeightWithNoBackButton;
                }

                const auto length = winrt::GridLengthHelper::FromPixels(backButtonRowHeight);
                rowDef.Height(length);
            }
        }
    }

    if (m_topNavGrid)
    {
        winrt::VisualStateManager::GoToState(*this, shouldShowBackButton ? L"BackButtonVisible" : L"BackButtonCollapsed", false /*useTransitions*/);
    }
    UpdateTitleBarPadding();
}

void NavigationView::UpdatePaneTitleMargins()
{
    if (!m_topNavGrid)
    {
        if (auto paneTitleFrameworkElement = m_paneTitleFrameworkElement.get())
        {
            double width = GetPaneToggleButtonWidth();

            if (ShouldShowBackButton() && IsOverlay())
            {
                width += c_backButtonWidth;
            }

            paneTitleFrameworkElement.Margin({ width, 0, 0, 0 }); // see "Hamburger title" on uni
        }
    }
}

void NavigationView::UpdateSelectionForMenuItems()
{
    // Allow customer to set selection by NavigationViewItem.IsSelected.
    // If there are more than two items are set IsSelected=true, the first one is actually selected.
    // If SelectedItem is set, IsSelected is ignored.
    //         <NavigationView.MenuItems>
    //              <NavigationViewItem Content = "Collection" IsSelected = "True" / >
    //         </NavigationView.MenuItems>
    if (!SelectedItem())
    {
        bool foundFirstSelected = false;

        // firstly check Menu items
        if (auto menuItems = MenuItems().try_as<winrt::IVector<winrt::IInspectable>>())
        {
            foundFirstSelected = UpdateSelectedItemFromMenuItems(winrt::ItemsSourceView(menuItems));
        }

        // then do same for footer items and tell wenever selected item alreadyfound in MenuItems
        if (auto footerItems = FooterMenuItems().try_as<winrt::IVector<winrt::IInspectable>>())
        {
            UpdateSelectedItemFromMenuItems(winrt::ItemsSourceView(footerItems), foundFirstSelected);
        }
    }
}

bool NavigationView::UpdateSelectedItemFromMenuItems(const winrt::ItemsSourceView& menuItems, bool foundFirstSelected)
{
    if (!m_appliedTemplate)
    {
        return foundFirstSelected;
    }

    for (int i = 0; i < menuItems.Count(); i++)
    {
        if (auto item = menuItems.GetAt(i).try_as<winrt::NavigationViewItem>())
        {
            if (item.IsSelected())
            {
                if (!foundFirstSelected)
                {
                    auto scopeGuard = gsl::finally([this]()
                        {
                            m_shouldIgnoreNextSelectionChange = false;
                        });
                    m_shouldIgnoreNextSelectionChange = true;
                    SelectedItem(item);
                    foundFirstSelected = true;
                }
                else if (item != SelectedItem())
                {
                    item.IsSelected(false);
                }
            }
        }
    }
    return foundFirstSelected;
}

void NavigationView::OnTitleBarMetricsChanged(const winrt::IInspectable& /*sender*/, const winrt::IInspectable& /*args*/)
{
    UpdateTitleBarPadding();
}

void NavigationView::OnTitleBarIsVisibleChanged(const winrt::CoreApplicationViewTitleBar& /*sender*/, const winrt::IInspectable& /*args*/)
{
    UpdateTitleBarPadding();
}

void NavigationView::ClosePaneIfNeccessaryAfterItemIsClicked(const winrt::NavigationViewItem& selectedContainer)
{
    if (IsPaneOpen() && DisplayMode() != winrt::NavigationViewDisplayMode::Expanded && !DoesNavigationViewItemHaveChildren(selectedContainer) && !m_shouldIgnoreNextSelectionChange)
    {
        ClosePane();
    }
}

bool NavigationView::NeedTopPaddingForRS5OrHigher(winrt::CoreApplicationViewTitleBar const& coreTitleBar)
{
    // Starting on RS5, we will be using the following IsVisible API together with ExtendViewIntoTitleBar
    // to decide whether to try to add top padding or not.
    // We don't add padding when in fullscreen or tablet mode.
    return coreTitleBar.IsVisible() && coreTitleBar.ExtendViewIntoTitleBar()
        && !IsFullScreenOrTabletMode();
}

void NavigationView::UpdateTitleBarPadding()
{
    if (!m_appliedTemplate)
    {
        return;
    }

    double topPadding = 0;

    if (auto coreTitleBar = m_coreTitleBar.get()) // null in win32
    {
        bool needsTopPadding = false;

        // Do not set a top padding when the IsTitleBarAutoPaddingEnabled property is set to False.
        if (IsTitleBarAutoPaddingEnabled())
        {
            if (!m_backButton)
            {
                needsTopPadding = true;
            }
            else if (!m_topNavGrid)
            {
                // For RS4 apps maintain the behavior that we shipped for RS4.
                // We keep this behavior for app compact purposes.
                needsTopPadding = !coreTitleBar.ExtendViewIntoTitleBar();
            }
            else
            {
                needsTopPadding = NeedTopPaddingForRS5OrHigher(coreTitleBar);
            }
        }

        if (needsTopPadding)
        {
            // Only add extra padding if the NavView is the "root" of the app,
            // but not if the app is expanding into the titlebar
            winrt::UIElement root = XamlRoot().Content();
            winrt::GeneralTransform gt = TransformToVisual(root);
            winrt::Point pos = gt.TransformPoint(winrt::Point());

            if (pos.Y == 0.0f)
            {
                topPadding = coreTitleBar.Height();
            }
        }
    }

    if (!m_topNavGrid)
    {
        if (auto fe = m_togglePaneTopPadding.get())
        {
            fe.Height(topPadding);
        }

        if (auto fe = m_contentPaneTopPadding.get())
        {
            fe.Height(topPadding);
        }
    }

    const auto paneTitleHolderFrameworkElement = m_paneTitleHolderFrameworkElement.get();
    const auto paneToggleButton = m_paneToggleButton.get();

    const bool setPaneTitleHolderFrameworkElementMargin = paneTitleHolderFrameworkElement && paneTitleHolderFrameworkElement.Visibility() == winrt::Visibility::Visible;
    const bool setPaneToggleButtonMargin = !setPaneTitleHolderFrameworkElementMargin && paneToggleButton && paneToggleButton.Visibility() == winrt::Visibility::Visible;

    if (setPaneTitleHolderFrameworkElementMargin || setPaneToggleButtonMargin)
    {
        auto thickness = winrt::ThicknessHelper::FromLengths(0, 0, 0, 0);

        if (ShouldShowBackButton())
        {
            if (IsOverlay())
            {
                thickness = winrt::ThicknessHelper::FromLengths(c_backButtonWidth, 0, 0, 0);
            }
            else
            {
                thickness = winrt::ThicknessHelper::FromLengths(0, c_backButtonHeight, 0, 0);
            }
        }
        else if (ShouldShowCloseButton() && IsOverlay())
        {
            thickness = winrt::ThicknessHelper::FromLengths(c_backButtonWidth, 0, 0, 0);
        }

        if (setPaneTitleHolderFrameworkElementMargin)
        {
            // The PaneHeader is hosted by PaneTitlePresenter and PaneTitleHolder.
            paneTitleHolderFrameworkElement.Margin(thickness);
        }
        else
        {
            // The PaneHeader is hosted by PaneToggleButton
            paneToggleButton.Margin(thickness);
        }
    }

    if (auto templateSettings = TemplateSettings())
    {
        // 0.0 and 0.00000000 is not the same in double world. try to reduce the number of TopPadding update event. epsilon is 0.1 here.
        if (fabs(templateSettings.TopPadding() - topPadding) > 0.1)
        {
            GetTemplateSettings()->TopPadding(topPadding);
        }
    }
}

void NavigationView::OnAutoSuggestBoxQuerySubmitted(const winrt::AutoSuggestBox& sender, const winrt::Microsoft::UI::Xaml::Controls::AutoSuggestBoxQuerySubmittedEventArgs& args)
{
    // When in compact or minimal, we want to close pane when an item gets chosen.
    if (DisplayMode() != winrt::NavigationViewDisplayMode::Expanded && args.ChosenSuggestion() != nullptr)
    {
        ClosePane();
    }
}

void NavigationView::RaiseDisplayModeChanged(const winrt::NavigationViewDisplayMode& displayMode)
{
    SetValue(s_DisplayModeProperty, box_value(displayMode));
    auto eventArgs = winrt::make_self<NavigationViewDisplayModeChangedEventArgs>();
    eventArgs->DisplayMode(displayMode);
    m_displayModeChangedEventSource(*this, *eventArgs);
}

// This method attaches the series of animations which are fired off dependent upon the amount
// of space give and the length of the strings involved. It occurs upon re-rendering.
void NavigationView::CreateAndAttachHeaderAnimation(const winrt::Visual& visual)
{
    auto compositor = visual.Compositor();
    auto cubicFunction = compositor.CreateCubicBezierEasingFunction({ 0.0f, 0.35f }, { 0.15f, 1.0f });
    auto moveAnimation = compositor.CreateVector3KeyFrameAnimation();
    moveAnimation.Target(L"Offset");
    moveAnimation.InsertExpressionKeyFrame(1.0f, L"this.FinalValue", cubicFunction);
    moveAnimation.Duration(200ms);

    auto collection = compositor.CreateImplicitAnimationCollection();
    collection.Insert(L"Offset", moveAnimation);
    visual.ImplicitAnimations(collection);
}

bool NavigationView::IsFullScreenOrTabletMode()
{
    // ApplicationView::GetForCurrentView() is an expensive call - make sure to cache the ApplicationView
    if (!m_applicationView)
    {
        if (winrt::CoreWindow::GetForCurrentThread())
        {
            try
            {
                m_applicationView = winrt::ViewManagement::ApplicationView::GetForCurrentView();
            }
            catch (winrt::hresult_error)
            {
                // Calling GetForCurrentView on threads without a CoreWindow throws an error.
            }
        }
    }

    // UIViewSettings::GetForCurrentView() is an expensive call - make sure to cache the UIViewSettings
    if (!m_uiViewSettings)
    {
        m_uiViewSettings = winrt::ViewManagement::UIViewSettings::GetForCurrentView();
    }

    bool isFullScreenMode = m_applicationView.IsFullScreenMode();
    bool isTabletMode = m_uiViewSettings.UserInteractionMode() == winrt::ViewManagement::UserInteractionMode::Touch;

    return isFullScreenMode || isTabletMode;
}

void NavigationView::SetDropShadow()
{
    const auto displayMode = DisplayMode();

    if (displayMode == winrt::NavigationViewDisplayMode::Compact || displayMode == winrt::NavigationViewDisplayMode::Minimal)
    {
        if (const auto shadowCaster = m_shadowCaster.get())
        {
            shadowCaster.Shadow(winrt::ThemeShadow{});

            const auto translation = shadowCaster.Translation();
            const double shadowDepth = unbox_value<double>(SharedHelpers::FindInApplicationResources(c_paneOverlayShadowDepthName, box_value(c_paneOverlayShadowDepth)));

            shadowCaster.Translation({ translation.x, translation.y, static_cast<float>(shadowDepth) });
        }
    }
}

void NavigationView::UnsetDropShadow()
{
    const auto shadowCaster = m_shadowCaster.get();

    if (const auto shadowCasterEaseOutStoryboard = m_shadowCasterEaseOutStoryboard.get())
    {
        shadowCasterEaseOutStoryboard.Begin();

        m_shadowCasterEaseOutStoryboardRevoker =
            shadowCasterEaseOutStoryboard.Completed(winrt::auto_revoke,
                {
                    [this, shadowCaster](auto const&, auto const&) { ShadowCasterEaseOutStoryboard_Completed(shadowCaster); }
                });
    }
}

void NavigationView::ShadowCasterEaseOutStoryboard_Completed(const winrt::Grid& shadowCaster)
{
    if (shadowCaster.Shadow())
    {
        shadowCaster.Shadow(nullptr);
    }
}

void NavigationView::UpdatePaneOverlayGroup()
{
    if (const auto splitView = m_rootSplitView.get())
    {
        if (IsPaneOpen() && (splitView.DisplayMode() == winrt::SplitViewDisplayMode::CompactOverlay || splitView.DisplayMode() == winrt::SplitViewDisplayMode::Overlay))
        {
            winrt::VisualStateManager::GoToState(*this, L"PaneOverlaying", true /*useTransitions*/);
        }
        else
        {
            winrt::VisualStateManager::GoToState(*this, L"PaneNotOverlaying", true /*useTransitions*/);
        }
    }
}

template<typename T> T NavigationView::GetContainerForData(const winrt::IInspectable& data)
{
    if (!data)
    {
        return nullptr;
    }

    if (auto nvi = data.try_as<T>())
    {
        return nvi;
    }

    // First conduct a basic top level search in main menu, which should succeed for a lot of scenarios.
    const auto mainRepeater = IsTopNavigationView() ? m_topNavRepeater.get() : m_leftNavRepeater.get();
    auto itemIndex = GetIndexFromItem(mainRepeater, data);
    if (itemIndex >= 0)
    {
        if (auto container = mainRepeater.TryGetElement(itemIndex))
        {
            return container.try_as<T>();
        }
    }

    // then look in footer menu
    const auto footerRepeater = IsTopNavigationView() ? m_topNavFooterMenuRepeater.get() : m_leftNavFooterMenuRepeater.get();
    itemIndex = GetIndexFromItem(footerRepeater, data);
    if (itemIndex >= 0)
    {
        if (auto container = footerRepeater.TryGetElement(itemIndex))
        {
            return container.try_as<T>();
        }
    }

    // If unsuccessful, unfortunately we are going to have to search through the whole tree
    // TODO: Either fix or remove implementation for TopNav.
    // It may not be required due to top nav rarely having realized children in its default state.
    if (auto const container = SearchEntireTreeForContainer(mainRepeater, data))
    {
        return container.try_as<T>();
    }

    if (auto const container = SearchEntireTreeForContainer(footerRepeater, data))
    {
        return container.try_as<T>();
    }

    return nullptr;
}

winrt::UIElement NavigationView::SearchEntireTreeForContainer(const winrt::ItemsRepeater& rootRepeater, const winrt::IInspectable& data)
{
    // TODO: Temporary inefficient solution that results in unnecessary time complexity, fix.
    const auto index = GetIndexFromItem(rootRepeater, data);
    if (index != -1)
    {
        return rootRepeater.TryGetElement(index);
    }

    for (int i = 0; i < GetContainerCountInRepeater(rootRepeater); i++)
    {
        if (auto const container = rootRepeater.TryGetElement(i))
        {
            if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
            {
                if (auto const nviRepeater = winrt::get_self<NavigationViewItem>(nvi)->GetRepeater())
                {
                    if (auto const foundElement = SearchEntireTreeForContainer(nviRepeater, data))
                    {
                        return foundElement;
                    }
                }
            }
        }
    }
    return nullptr;
}

// Binds a container that is not in a repeater to its item, if its template has compiled bindings. Returns false if it has none.
// A repeater runs later phases when there is time. Here all of them run now: without the phase that binds the children, a reused
// container still has the children of its previous item.
static bool ProcessCompiledBindings(const winrt::NavigationViewItem& container, const winrt::IInspectable& item, int index)
{
    auto const component = CachedVisualTreeHelpers::GetDataTemplateComponent(container);
    if (!component)
    {
        return false;
    }

    component.Recycle();
    int phase = VirtualizationInfo::PhaseReachedEnd;
    int nextPhase = 0;
    while (nextPhase > phase)
    {
        phase = nextPhase;
        component.ProcessBindings(item, index, phase, nextPhase);
    }
    return true;
}

// Calls action with a container for an item that has none in a repeater, for example because the overflow menu is closed.
void NavigationView::UseTemporaryContainer(const winrt::IInspectable& item, int index, const std::function<void(const winrt::NavigationViewItem&)>& action)
{
    if (!item)
    {
        return;
    }

    if (item.try_as<winrt::NavigationViewItemBase>())
    {
        // The item is its own container.
        if (auto const nvi = item.try_as<winrt::NavigationViewItem>())
        {
            action(nvi);
        }
        return;
    }

    auto const container = ResolveContainerForItem(item);
    if (!container)
    {
        return;
    }

    // The container was requested without a parent, so it is also recycled without one. Otherwise the recycle pool records an owner
    // that does not contain it.
    auto recycleContainer = gsl::finally([this, &container]() { RecycleContainer(container); });

    if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
    {
        if (ProcessCompiledBindings(nvi, item, index))
        {
            action(nvi);
            return;
        }

        auto const itemAsFE = item.try_as<winrt::FrameworkElement>();
        auto const itemDataContext = itemAsFE ? itemAsFE.DataContext() : nullptr;
        nvi.DataContext(itemDataContext ? itemDataContext : item);
        auto clearDataContext = gsl::finally([&nvi]() { nvi.DataContext(nullptr); });
        action(nvi);
    }
}

winrt::IndexPath NavigationView::SearchEntireTreeForIndexPath(const winrt::ItemsRepeater& rootRepeater, const winrt::IInspectable& data, bool isFooterRepeater)
{
    for (int i = 0; i < GetContainerCountInRepeater(rootRepeater); i++)
    {
        if (auto const container = rootRepeater.TryGetElement(i))
        {
            if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
            {
                auto const ip = winrt::make<IndexPath>(std::vector<int>({ isFooterRepeater ? c_footerMenuBlockIndex : c_mainMenuBlockIndex, i }));
                if (auto const indexPath = SearchEntireTreeForIndexPath(nvi, data, ip))
                {
                    return indexPath;
                }
            }
        }
    }
    return nullptr;
}

// Searches the children of the items in the top bar and its overflow menu. This goes through the source, because its indices are the
// ones in the path, and they do not depend on where an item is at the moment.
winrt::IndexPath NavigationView::SearchTopNavMenuItemsForIndexPath(const winrt::IInspectable& data)
{
    for (int i = 0; i < m_topDataProvider.KnownItemCount(); i++)
    {
        winrt::IndexPath foundPath{ nullptr };
        auto const search = [this, i, &data, &foundPath](const winrt::NavigationViewItem& nvi)
        {
            foundPath = SearchEntireTreeForIndexPath(nvi, data, winrt::make<IndexPath>(std::vector<int>({ c_mainMenuBlockIndex, i })));
        };

        if (auto const container = GetContainerForIndex(i, false /*inFooter*/))
        {
            if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
            {
                search(nvi);
            }
        }
        else if (!m_topDataProvider.HasPendingChange())
        {
            // The overflow menu is closed, or the item is entering or leaving the bar.
            const auto generation = m_topDataProviderChangeGeneration;
            auto const item = m_topDataProvider.GetAt(i);
            UseTemporaryContainer(item, i, search);

            if (foundPath && m_topDataProviderChangeGeneration != generation)
            {
                // The bindings of the container can run app code that changes the menu items, so the item can have another index now.
                std::vector<int> indices{ c_mainMenuBlockIndex, m_topDataProvider.IndexOf(item) };
                for (int depth = 2; depth < foundPath.GetSize(); depth++)
                {
                    indices.push_back(foundPath.GetAt(depth));
                }
                return indices[1] == s_itemNotFound ? nullptr : winrt::make<IndexPath>(indices);
            }
        }

        if (foundPath)
        {
            return foundPath;
        }
    }
    return nullptr;
}

// There are two possibilities here if the passed in item has children. Either the children of the passed in container have already been realized,
// in which case we simply just iterate through the children containers, or they have not been realized yet and we have to iterate through the data
// and manually realize each item.
winrt::IndexPath NavigationView::SearchEntireTreeForIndexPath(const winrt::NavigationViewItem& parentContainer, const winrt::IInspectable& data, const winrt::IndexPath& ip)
{
    bool areChildrenRealized = false;
    if (auto const childrenRepeater = winrt::get_self<NavigationViewItem>(parentContainer)->GetRepeater())
    {
        if (DoesRepeaterHaveRealizedContainers(childrenRepeater))
        {
            areChildrenRealized = true;
            for (int i = 0; i < GetContainerCountInRepeater(childrenRepeater); i++)
            {
                if (auto const container = childrenRepeater.TryGetElement(i))
                {
                    if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
                    {
                        auto const newIndexPath = winrt::get_self<IndexPath>(ip)->CloneWithChildIndex(i);
                        if (nvi.Content() == data)
                        {
                            return newIndexPath;
                        }
                        else
                        {
                            if (auto const foundIndexPath = SearchEntireTreeForIndexPath(nvi, data, newIndexPath))
                            {
                                return foundIndexPath;
                            }
                        }
                    }
                }
                else
                {
                    // We found an unrealized child, so we'll want to manually realize and search if we don't find the item.
                    areChildrenRealized = false;
                }
            }
        }
    }

    //If children are not realized, manually realize and search.
    if (!areChildrenRealized)
    {
        if (auto const childrenData = GetChildren(parentContainer))
        {
            // Get children data in an enumarable form
            auto newDataSource = childrenData.try_as<winrt::ItemsSourceView>();
            if (childrenData && !newDataSource)
            {
                newDataSource = winrt::ItemsSourceView(childrenData);
            }

            for (int i = 0; i < newDataSource.Count(); i++)
            {
                auto const newIndexPath = winrt::get_self<IndexPath>(ip)->CloneWithChildIndex(i);
                auto const childData = newDataSource.GetAt(i);
                if (childData == data)
                {
                    return newIndexPath;
                }
                else
                {
                    // Resolve databinding for item and search through that item's children
                    if (auto const nvib = ResolveContainerForItem(childData))
                    {
                        if (auto const nvi = nvib.try_as<winrt::NavigationViewItem>())
                        {
                            ProcessCompiledBindings(nvi, childData, i);

                            if (auto const foundIndexPath = SearchEntireTreeForIndexPath(nvi, data, newIndexPath))
                            {
                                return foundIndexPath;
                            }

                            //TODO: Recycle container!
                        }
                    }
                }
            }
        }
    }

    return nullptr;
}

winrt::IndexPath NavigationView::SearchEntireTreeForIndexPath(const winrt::IInspectable& items, const winrt::IInspectable& data, const winrt::IndexPath& ip)
{
    auto const menuItems = NavigationViewItemBase::GetMenuItems(items);
    for (int i = 0; i < static_cast<int>(menuItems.size()); i++)
    {
        auto const& item = menuItems[i];
        if (item == data)
        {
            return winrt::get_self<IndexPath>(ip)->CloneWithChildIndex(i);
        }
        if (auto const nvi = item.try_as<winrt::NavigationViewItem>())
        {
            if (auto const children = GetChildren(nvi))
            {
                if (auto const childPath = SearchEntireTreeForIndexPath(children, data, winrt::get_self<IndexPath>(ip)->CloneWithChildIndex(i)))
                {
                    return childPath;
                }
            }
        }
    }
    return nullptr;
}

winrt::NavigationViewItemBase NavigationView::ResolveContainerForItem(const winrt::IInspectable& item)
{
    auto const args = winrt::ElementFactoryGetArgs();
    args.Data(item);

    if (auto container = m_navigationViewItemsFactory.get()->GetElement(args))
    {
        if (auto nvib = container.try_as<winrt::NavigationViewItemBase>())
        {
            return nvib;
        }
    }
    return nullptr;
}

void NavigationView::RecycleContainer(const winrt::UIElement& container)
{
    auto const args = winrt::ElementFactoryRecycleArgs();
    args.Element(container);
    m_navigationViewItemsFactory.get()->RecycleElement(args);
}

int NavigationView::GetContainerCountInRepeater(const winrt::ItemsRepeater& ir)
{
    if (ir)
    {
        if (auto const repeaterItemSourceView = ir.ItemsSourceView())
        {
            return repeaterItemSourceView.Count();
        }
    }
    return -1;
}

bool NavigationView::DoesRepeaterHaveRealizedContainers(const winrt::ItemsRepeater& ir)
{
    if (ir)
    {
        if (ir.TryGetElement(0))
        {
            return true;
        }
    }
    return false;
}

int NavigationView::GetIndexFromItem(const winrt::ItemsRepeater& ir, const winrt::IInspectable& data)
{
    if (ir)
    {
        if (auto itemsSourceView = ir.ItemsSourceView())
        {
            return itemsSourceView.IndexOf(data);
        }
    }
    return -1;
}

winrt::IInspectable NavigationView::GetItemFromIndex(const winrt::ItemsRepeater& ir, int index)
{
    if (ir)
    {
        if (auto itemsSourceView = ir.ItemsSourceView())
        {
            return itemsSourceView.GetAt(index);
        }
    }
    return nullptr;
}

winrt::IndexPath NavigationView::GetIndexPathOfItem(const winrt::IInspectable& data)
{
    if (!data)
    {
        return winrt::make<IndexPath>(std::vector<int>(0));
    }

    if (auto const nvib = data.try_as<winrt::NavigationViewItemBase>())
    {
        return GetIndexPathForContainer(nvib);
    }

    // In the databinding scenario, we need to conduct a search where we go through every item,
    // realizing it if necessary.
    if (IsTopNavigationView())
    {
        if (!m_topDataProvider.HasPendingChange())
        {
            if (const int topIndex = m_topDataProvider.IndexOf(data); topIndex != s_itemNotFound)
            {
                return winrt::make<IndexPath>(std::vector<int>({ c_mainMenuBlockIndex, topIndex }));
            }
        }

        // First search through primary list and overflow
        if (auto const ip = SearchTopNavMenuItemsForIndexPath(data))
        {
            return ip;
        }

        // If item was not located in primary list and overflow, search through footer
        if (auto const ip = SearchEntireTreeForIndexPath(m_topNavFooterMenuRepeater.get(), data, true /*isFooterRepeater*/))
        {
            return ip;
        }
    }
    else
    {
        if (auto const ip = SearchEntireTreeForIndexPath(m_leftNavRepeater.get(), data, false /*isFooterRepeater*/))
        {
            return ip;
        }

        // If item was not located in primary list, search through footer
        if (auto const ip = SearchEntireTreeForIndexPath(m_leftNavFooterMenuRepeater.get(), data, true /*isFooterRepeater*/))
        {
            return ip;
        }
    }

    return winrt::make<IndexPath>(std::vector<int>(0));
}

winrt::UIElement NavigationView::GetContainerForIndex(int index, bool inFooter)
{
    if (IsTopNavigationView())
    {
        // A stale index path can outlive an item removed during a selection callback.
        if (!inFooter && (index < 0 || index >= m_topDataProvider.KnownItemCount()))
        {
            return nullptr;
        }

        // Get the repeater that is presenting the first item
        auto ir = inFooter ? m_topNavFooterMenuRepeater.get()
            : (m_topDataProvider.IsItemInPrimaryList(index) ? m_topNavRepeater.get() : m_topNavRepeaterOverflowView.get());

            // Get the index of the item in the repeater
            const auto irIndex = inFooter ? index : m_topDataProvider.ConvertOriginalIndexToIndex(index);

        // Get the container of the first item
        if (ir)
        {
            if (auto const container = ir.TryGetElement(irIndex))
            {
                return container;
            }
        }
    }
    else
    {
        // A custom template may not have MenuItemsHost or FooterMenuItemsHost.
        if (auto const ir = inFooter ? m_leftNavFooterMenuRepeater.get() : m_leftNavRepeater.get())
        {
            if (auto container = ir.TryGetElement(index))
            {
                return container.try_as<winrt::NavigationViewItemBase>();
            }
        }
    }
    return nullptr;
}

winrt::NavigationViewItemBase NavigationView::GetContainerForIndexPath(const winrt::IndexPath& ip, bool lastVisible, bool forceRealize)
{
    if (ip && ip.GetSize() > 0)
    {
        if (auto const container = GetContainerForIndex(ip.GetAt(1), ip.GetAt(0) == c_footerMenuBlockIndex /*inFooter*/))
        {
            if (lastVisible)
            {
                if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
                {
                    if (!nvi.IsExpanded())
                    {
                        return nvi;
                    }
                }
            }

            // TODO: Fix below for top flyout scenario once the flyout is introduced in the XAML.
            // We want to be able to retrieve containers for items that are in the flyout.
            // This will return nullptr if requesting children containers of
            // items in the primary list, or unrealized items in the overflow popup.
            // However this should not happen.
            return GetContainerForIndexPath(container, ip, lastVisible, forceRealize);
        }
    }
    return nullptr;
}


winrt::NavigationViewItemBase NavigationView::GetContainerForIndexPath(const winrt::UIElement& firstContainer, const winrt::IndexPath& ip, bool lastVisible, bool forceRealize)
{
    auto container = firstContainer;
    if (ip.GetSize() > 2)
    {
        for (int i = 2; i < ip.GetSize(); i++)
        {
            bool succeededGettingNextContainer = false;
            if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
            {
                if (lastVisible && nvi.IsExpanded() == false)
                {
                    return nvi;
                }

                if (auto const nviRepeater = winrt::get_self<NavigationViewItem>(nvi)->GetRepeater())
                {
                    auto const index = ip.GetAt(i);
                    // GetOrCreateElement throws if the list is shorter, for example because a later x:Phase binds the children.
                    const bool canCreate = forceRealize && index < GetContainerCountInRepeater(nviRepeater);
                    if (auto const nextContainer = canCreate ? nviRepeater.GetOrCreateElement(index) : nviRepeater.TryGetElement(index))
                    {
                        container = nextContainer;
                        succeededGettingNextContainer = true;
                    }
                }
            }
            // If any of the above checks failed, it means something went wrong and we have an index for a non-existent repeater.
            if (!succeededGettingNextContainer)
            {
                return nullptr;
            }
        }
    }
    return container.try_as<winrt::NavigationViewItemBase>();
}

bool NavigationView::IsContainerTheSelectedItemInTheSelectionModel(const winrt::NavigationViewItemBase& nvib)
{
    if (auto selectedItem = m_selectionModel.SelectedItem())
    {
        auto selectedItemContainer = selectedItem.try_as<winrt::NavigationViewItemBase>();
        if (!selectedItemContainer)
        {
            selectedItemContainer = GetContainerForIndexPath(m_selectionModel.SelectedIndex());
        }

        return selectedItemContainer == nvib;
    }
    return false;
}

winrt::ItemsRepeater NavigationView::LeftNavRepeater()
{
    return m_leftNavRepeater.get();
}

winrt::NavigationViewItem NavigationView::GetSelectedContainer()
{
    if (auto selectedItem = SelectedItem())
    {
        if (auto selectedItemContainer = selectedItem.try_as<winrt::NavigationViewItem>())
        {
            return selectedItemContainer;
        }
        else
        {
            return NavigationViewItemOrSettingsContentFromData(selectedItem);
        }
    }
    return nullptr;
}

void NavigationView::Expand(const winrt::NavigationViewItem& item)
{
    ChangeIsExpandedNavigationViewItem(item, true /*isExpanded*/);
}

void NavigationView::Collapse(const winrt::NavigationViewItem& item)
{
    ChangeIsExpandedNavigationViewItem(item, false /*isExpanded*/);
}

bool NavigationView::DoesNavigationViewItemHaveChildren(const winrt::NavigationViewItem& nvi)
{
    if (nvi.MenuItemsSource()) {
        if (const auto sourceView = winrt::make<InspectingDataSource>(nvi.MenuItemsSource()))
        {
            return sourceView.Count() > 0;
        }
    }
    return nvi.MenuItems().Size() > 0 || nvi.HasUnrealizedChildren();
}

void NavigationView::ToggleIsExpandedNavigationViewItem(const winrt::NavigationViewItem& nvi)
{
    ChangeIsExpandedNavigationViewItem(nvi, !nvi.IsExpanded());
}

void NavigationView::ChangeIsExpandedNavigationViewItem(const winrt::NavigationViewItem& nvi, bool isExpanded)
{
    if (DoesNavigationViewItemHaveChildren(nvi))
    {
        nvi.IsExpanded(isExpanded);
    }
}

winrt::NavigationViewItem NavigationView::FindLowestLevelContainerToDisplaySelectionIndicator()
{
    // With nothing selected, never light an ancestor from a stale selection model path.
    if (!SelectedItem())
    {
        return nullptr;
    }

    auto indexIntoIndex = 1;
    auto const selectedIndex = m_selectionModel.SelectedIndex();
    if (selectedIndex && selectedIndex.GetSize() > 1)
    {
        if (auto container = GetContainerForIndex(selectedIndex.GetAt(indexIntoIndex), selectedIndex.GetAt(0) == c_footerMenuBlockIndex /* inFooter */))
        {
            if (auto nvi = container.try_as<winrt::NavigationViewItem>())
            {
                auto nviImpl = winrt::get_self<NavigationViewItem>(nvi);
                auto isRepeaterVisible = nviImpl->IsRepeaterVisible();
                while (nvi && isRepeaterVisible && !nvi.IsSelected() && nvi.IsChildSelected())
                {
                    indexIntoIndex++;
                    isRepeaterVisible = false;
                    if (auto const repeater = nviImpl->GetRepeater())
                    {
                        if (auto const childContainer = repeater.TryGetElement(selectedIndex.GetAt(indexIntoIndex)))
                        {
                            nvi = childContainer.try_as<winrt::NavigationViewItem>();
                            nviImpl = winrt::get_self<NavigationViewItem>(nvi);
                            isRepeaterVisible = nviImpl->IsRepeaterVisible();
                        }
                    }
                }
                return nvi;
            }
        }
    }
    return nullptr;
}

void NavigationView::ShowHideChildrenItemsRepeater(const winrt::NavigationViewItem& nvi)
{
    auto nviImpl = winrt::get_self<NavigationViewItem>(nvi);

    nviImpl->ShowHideChildren();

    if (nviImpl->ShouldRepeaterShowInFlyout())
    {
        nvi.IsExpanded() ? m_lastItemExpandedIntoFlyout.set(nvi) : m_lastItemExpandedIntoFlyout.set(nullptr);
    }

    // If SelectedItem is being hidden/shown, animate SelectionIndicator
    if (!nvi.IsSelected() && nvi.IsChildSelected())
    {
        if (!nviImpl->IsRepeaterVisible() && nvi.IsChildSelected())
        {
            AnimateSelectionChanged(nvi);
        }
        else
        {
            AnimateSelectionChanged(FindLowestLevelContainerToDisplaySelectionIndicator());
        }
    }

    nviImpl->RotateExpandCollapseChevron(nvi.IsExpanded());
}

winrt::IInspectable NavigationView::GetChildren(const winrt::NavigationViewItem& nvi)
{
    if (nvi.MenuItems().Size() > 0)
    {
        return nvi.MenuItems();
    }
    return nvi.MenuItemsSource();
}

winrt::ItemsRepeater NavigationView::GetChildRepeaterForIndexPath(const winrt::IndexPath& ip)
{
    if (auto const container = GetContainerForIndexPath(ip).try_as<winrt::NavigationViewItem>())
    {
        return winrt::get_self<NavigationViewItem>(container)->GetRepeater();
    }
    return nullptr;
}


winrt::IInspectable NavigationView::GetChildrenForItemInIndexPath(const winrt::IndexPath& ip, bool forceRealize)
{
    if (ip && ip.GetSize() > 1)
    {
        const bool inFooter = ip.GetAt(0) == c_footerMenuBlockIndex;
        const int topIndex = ip.GetAt(1);
        if (auto const container = GetContainerForIndex(topIndex, inFooter))
        {
            return GetChildrenForItemInIndexPath(container, ip, forceRealize);
        }

        if (forceRealize && !inFooter && IsTopNavigationView() &&
            topIndex >= 0 && topIndex < m_topDataProvider.Size())
        {
            winrt::IInspectable children{ nullptr };
            UseTemporaryContainer(m_topDataProvider.GetAt(topIndex), topIndex, [this, &ip, forceRealize, &children](const winrt::NavigationViewItem& nvi)
            {
                children = GetChildrenForItemInIndexPath(nvi, ip, forceRealize);
            });
            return children;
        }
    }
    return nullptr;
}

winrt::IInspectable NavigationView::GetChildrenForItemInIndexPath(const winrt::UIElement& firstContainer, const winrt::IndexPath& ip, bool forceRealize)
{
    auto container = firstContainer;
    bool shouldRecycleContainer = false;
    if (ip.GetSize() > 2)
    {
        for (int i = 2; i < ip.GetSize(); i++)
        {
            bool succeededGettingNextContainer = false;
            if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
            {
                auto const nextContainerIndex = ip.GetAt(i);
                auto const nviRepeater = winrt::get_self<NavigationViewItem>(nvi)->GetRepeater();
                if (nviRepeater && DoesRepeaterHaveRealizedContainers(nviRepeater))
                {
                    if (auto const nextContainer = nviRepeater.TryGetElement(nextContainerIndex))
                    {
                        container = nextContainer;
                        succeededGettingNextContainer = true;
                    }
                }
                else if (forceRealize)
                {
                    if (auto const childrenData = GetChildren(nvi))
                    {
                        if (shouldRecycleContainer)
                        {
                            RecycleContainer(nvi);
                            shouldRecycleContainer = false;
                        }

                        // Get children data in an enumarable form
                        auto newDataSource = childrenData.try_as<winrt::ItemsSourceView>();
                        if (childrenData && !newDataSource)
                        {
                            newDataSource = winrt::ItemsSourceView(childrenData);
                        }

                        if (auto const data = newDataSource.GetAt(nextContainerIndex))
                        {
                            // Resolve databinding for item and search through that item's children
                            if (auto const nvib = ResolveContainerForItem(data))
                            {
                                if (auto const nextContainer = nvib.try_as<winrt::NavigationViewItem>())
                                {
                                    ProcessCompiledBindings(nextContainer, data, nextContainerIndex);

                                    container = nextContainer;
                                    shouldRecycleContainer = true;
                                    succeededGettingNextContainer = true;
                                }
                            }
                        }
                    }
                }

            }
            // If any of the above checks failed, it means something went wrong and we have an index for a non-existent repeater.
            if (!succeededGettingNextContainer)
            {
                return nullptr;
            }
        }
    }

    if (auto const nvi = container.try_as<winrt::NavigationViewItem>())
    {
        auto const children = GetChildren(nvi);
        if (shouldRecycleContainer)
        {
            RecycleContainer(nvi);
        }
        return children;
    }

    return nullptr;
}

void NavigationView::RaiseExpandingEvent(const winrt::NavigationViewItemBase& container)
{
    auto eventArgs = winrt::make_self<NavigationViewItemExpandingEventArgs>(*this);
    eventArgs->ExpandingItemContainer(container);
    m_expandingEventSource(*this, *eventArgs);
}

void NavigationView::RaiseCollapsedEvent(const winrt::NavigationViewItemBase& container)
{
    auto eventArgs = winrt::make_self<NavigationViewItemCollapsedEventArgs>(*this);
    eventArgs->CollapsedItemContainer(container);
    m_collapsedEventSource(*this, *eventArgs);
}

bool NavigationView::IsTopLevelItem(const winrt::NavigationViewItemBase& nvib)
{
    return IsRootItemsRepeater(GetParentItemsRepeaterForContainer(nvib));
}

// Returns true if the item lives in the left pane's PaneFooter or PaneCustomContent (and is not nested inside another item).
bool NavigationView::IsInLeftPaneFooterOrCustomContent(const winrt::NavigationViewItemBase& nvib)
{
    auto const footerContentBorder = m_leftNavFooterContentBorder.get();
    auto const paneCustomContentBorder = m_leftNavPaneCustomContentBorder.get();
    if (!footerContentBorder && !paneCustomContentBorder)
    {
        return false;
    }

    winrt::NavigationView const navView = *this;
    auto parent = winrt::VisualTreeHelper::GetParent(nvib);
    while (parent)
    {
        if (parent == footerContentBorder || parent == paneCustomContentBorder)
        {
            return true;
        }
        if (parent == navView || parent.try_as<winrt::NavigationViewItemBase>())
        {
            return false;
        }
        parent = winrt::VisualTreeHelper::GetParent(parent);
    }
    return false;
}

bool NavigationView::IsVisible(const winrt::DependencyObject& obj)
{
    // We'll go up the visual tree until we find this NavigationView.
    // If everything up the tree was visible, then this object was visible.
    winrt::DependencyObject current = obj;
    winrt::NavigationView navView = *this;

    while (current && current != navView)
    {
        if (auto currentAsUIE = current.try_as<winrt::UIElement>())
        {
            if (currentAsUIE.Visibility() != winrt::Visibility::Visible)
            {
                return false;
            }
        }

        current = winrt::VisualTreeHelper::GetParent(current);
    }

    // If we found this NavigationView, then this is both in the visual tree and visible.
    // Otherwise, it's not in the visual tree, and thus is not visible.
    return current == navView;
}

void NavigationView::OnSelectedItemLayoutUpdated(const winrt::IInspectable& sender, const winrt::IInspectable&)
{
    m_selectedItemLayoutUpdatedRevoker.revoke();

    if (m_isSelectionChangedPending)
    {
        m_isSelectionChangedPending = false;

        auto item = m_pendingSelectionChangedItem;
        auto direction = m_pendingSelectionChangedDirection;

        m_pendingSelectionChangedItem = nullptr;
        m_pendingSelectionChangedDirection = NavigationRecommendedTransitionDirection::Default;

        if (auto const nvi = NavigationViewItemOrSettingsContentFromData(item))
        {
            AnimateSelectionChanged(nvi);
        }

        RaiseSelectionChangedEvent(item, IsSettingsItem(item), direction);
    }
    else if (auto const selectedItem = SelectedItem())
    {
        // The Low-priority fallback may already have completed SelectionChanged before this container finished
        // realizing (for example, selecting a child while its parent is expanding, or expanding a collapsed parent
        // whose child was already selected). Move the selection indicator to the newly realized visible container
        // without raising a duplicate SelectionChanged event. Guard with m_selectionChangeGeneration because
        // container lookup can invoke app ItemsSourceView.IndexOf and re-entrantly clear or redirect selection.
        const auto generation = m_selectionChangeGeneration;
        if (auto const nvi = NavigationViewItemOrSettingsContentFromData(selectedItem))
        {
            if (m_selectionChangeGeneration == generation && IsVisible(nvi))
            {
                AnimateSelectionChanged(nvi);
            }
        }
    }
}
