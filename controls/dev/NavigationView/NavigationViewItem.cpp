// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>

#include "NavigationView.h"
#include "NavigationViewItem.h"
#include "NavigationViewItemAutomationPeer.h"
#include "StackLayout.h"
#include "Utils.h"

static constexpr wstring_view c_navigationViewItemPresenterName = L"NavigationViewItemPresenter"sv;
static constexpr auto c_repeater = L"NavigationViewItemMenuItemsHost"sv;
static constexpr auto c_rootGrid = L"NVIRootGrid"sv;
static constexpr auto c_flyoutContentGrid = L"FlyoutContentGrid"sv;

// Visual States
static constexpr auto c_pressedSelected = L"PressedSelected"sv;
static constexpr auto c_pointerOverSelected = L"PointerOverSelected"sv;
static constexpr auto c_selected = L"Selected"sv;
static constexpr auto c_pressed = L"Pressed"sv;
static constexpr auto c_pointerOver = L"PointerOver"sv;
static constexpr auto c_disabled = L"Disabled"sv;
static constexpr auto c_enabled = L"Enabled"sv;
static constexpr auto c_normal = L"Normal"sv;
static constexpr auto c_chevronHidden = L"ChevronHidden"sv;
static constexpr auto c_chevronVisibleOpen = L"ChevronVisibleOpen"sv;
static constexpr auto c_chevronVisibleClosed = L"ChevronVisibleClosed"sv;

static constexpr auto c_normalChevronHidden = L"NormalChevronHidden"sv;
static constexpr auto c_normalChevronVisibleOpen = L"NormalChevronVisibleOpen"sv;
static constexpr auto c_normalChevronVisibleClosed = L"NormalChevronVisibleClosed"sv;
static constexpr auto c_pointerOverChevronHidden = L"PointerOverChevronHidden"sv;
static constexpr auto c_pointerOverChevronVisibleOpen = L"PointerOverChevronVisibleOpen"sv;
static constexpr auto c_pointerOverChevronVisibleClosed = L"PointerOverChevronVisibleClosed"sv;
static constexpr auto c_pressedChevronHidden = L"PressedChevronHidden"sv;
static constexpr auto c_pressedChevronVisibleOpen = L"PressedChevronVisibleOpen"sv;
static constexpr auto c_pressedChevronVisibleClosed = L"PressedChevronVisibleClosed"sv;

NavigationViewItem::NavigationViewItem()
{
    SetDefaultStyleKey(this);
    SetValue(s_MenuItemsProperty, winrt::make<Vector<winrt::IInspectable>>());
    // Application DragStarting handlers can defer dispatch, so end the press first.
    DragStarting({ this, &NavigationViewItem::OnDragStarting });
    // IsEnabledChanged is raised asynchronously; input can arrive before it. Cancel item-owned presses synchronously.
    m_isEnabledPropertyChangedRevoker = RegisterPropertyChanged(*this, winrt::Control::IsEnabledProperty(), { this, &NavigationViewItem::OnIsEnabledPropertyChanged });
    // Leaving the tree drops capture without a reliable notification.
    Unloaded({ this, &NavigationViewItem::OnUnloaded });
    // Item-owned presses end in these handlers. Like DragStarting, register them before application handlers on the
    // item, so app PointerReleased code that releases capture can't cancel the press before its click is processed.
    if (auto const self = try_as<winrt::UIElement>())
    {
        self.AddHandler(winrt::UIElement::PointerReleasedEvent(), winrt::box_value(winrt::PointerEventHandler({ this, &NavigationViewItem::OnItemPointerReleased })), true /*handledEventsToo*/);
        self.AddHandler(winrt::UIElement::PointerCanceledEvent(), winrt::box_value(winrt::PointerEventHandler({ this, &NavigationViewItem::OnItemPointerCanceled })), true /*handledEventsToo*/);
        self.AddHandler(winrt::UIElement::PointerCaptureLostEvent(), winrt::box_value(winrt::PointerEventHandler({ this, &NavigationViewItem::OnItemPointerCanceled })), true /*handledEventsToo*/);
    }

    // Items outside a NavigationView-owned repeater are only prepared on load (see OnLoaded), and they can be
    // moved to a different host later (for example from MenuItems to PaneFooter or Content).
    Loaded({ this, &NavigationViewItem::OnLoaded });
}

void NavigationViewItem::UpdateVisualStateNoTransition()
{
    UpdateVisualState(false /*useTransition*/);
}

void NavigationViewItem::OnNavigationViewItemBaseDepthChanged()
{
    UpdateItemIndentation();
    PropagateDepthToChildren(Depth() + 1);
}

void NavigationViewItem::OnNavigationViewItemBaseIsSelectedChanged()
{
    UpdateVisualStateForPointer();
    // Cleared and removed containers keep their weak owner, so check membership before its SelectionModel is read.
    if (!IsInNavigationViewOwnedRepeater() && IsInNavigationViewMenu())
    {
        winrt::get_self<NavigationView>(GetNavigationView())->OnNavigationViewItemIsSelectedPropertyChanged(*this, s_IsSelectedProperty);
    }
}

void NavigationViewItem::OnNavigationViewItemBaseParentChanged()
{
    // The children of a moved item still use the previous NavigationView's item template and handlers.
    if (m_repeater)
    {
        auto const navigationView = GetNavigationView();
        if (navigationView && navigationView != m_menuItemsHostOwner.get())
        {
            HookMenuItemsHost(navigationView);
        }
    }
    UpdateRepeaterItemsSource();
}

void NavigationViewItem::OnNavigationViewItemBasePositionChanged()
{
    UpdateVisualStateNoTransition();
    ReparentRepeater();
}

void NavigationViewItem::OnApplyTemplate()
{
    // Stop UpdateVisualState before template is applied. Otherwise the visuals may be unexpected
    m_appliedTemplate = false;
    m_restoreToExpandedState = false;

    UnhookEventsAndClearFields();

    NavigationViewItemBase::OnApplyTemplate();

    // Find selection indicator
    // Retrieve pointers to stable controls 
    winrt::IControlProtected controlProtected = *this;
    m_helper.Init(controlProtected);

    if (auto rootGrid = GetTemplateChildT<winrt::Grid>(c_rootGrid, controlProtected))
    {
        m_rootGrid.set(rootGrid);

        if (auto flyoutBase = winrt::FlyoutBase::GetAttachedFlyout(rootGrid))
        {
            m_flyoutClosingRevoker = flyoutBase.Closing(winrt::auto_revoke, { this, &NavigationViewItem::OnFlyoutClosing });
        }
    }

    HookInputEvents(controlProtected);

    m_isEnabledChangedRevoker = IsEnabledChanged(winrt::auto_revoke, { this,  &NavigationViewItem::OnIsEnabledChanged });

    m_toolTip.set(GetTemplateChildT<winrt::ToolTip>(L"ToolTip"sv, controlProtected));

    if (auto splitView = GetSplitView())
    {
        PrepNavigationViewItem(splitView);
    }

    if (HasPotentialChildren())
    {
        LoadMenuItemsHost();
        UpdateRepeaterItemsSource();
    }

    m_flyoutContentGrid.set(GetTemplateChildT<winrt::Grid>(c_flyoutContentGrid, controlProtected));

    m_appliedTemplate = true;

    UpdateItemIndentation();
    UpdateVisualStateNoTransition();
    ReparentRepeater();
    // We dont want to update the repeater visibilty during OnApplyTemplate if NavigationView is in a mode when items are shown in a flyout
    if (!ShouldRepeaterShowInFlyout())
    {
        ShowHideChildren();
    }

    auto visual = winrt::ElementCompositionPreview::GetElementVisual(*this);
    NavigationView::CreateAndAttachHeaderAnimation(visual);
}

void NavigationViewItem::LoadElementsForDisplayingChildren()
{
    m_hasHadChildren = true;
    
    LoadMenuItemsHost();
    
    if (auto nvip = GetPresenter())
    {
        nvip->LoadChevron();
        UpdateVisualStateForChevron();
    }
}

void NavigationViewItem::LoadMenuItemsHost()
{
    // verify repeater is not already loaded
    if (m_repeater != nullptr) 
    { 
        return; 
    }

    if (auto const navigationView = GetNavigationView())
    {
        if (auto repeater = GetTemplateChildT<winrt::ItemsRepeater>(c_repeater, *this))
        {
            m_repeater.set(repeater);

            if (auto stackLayout = repeater.Layout().try_as<winrt::StackLayout>())
            {
                auto stackLayoutImpl = winrt::get_self<StackLayout>(stackLayout);
                stackLayoutImpl->IsVirtualizationEnabled(false);
            }

            HookMenuItemsHost(navigationView);
        }
    }
}

void NavigationViewItem::HookMenuItemsHost(const winrt::NavigationView& navigationView)
{
    auto const repeater = m_repeater.get();
    auto const nvImpl = winrt::get_self<NavigationView>(navigationView);

    // A NavigationView that is gone can't handle the clearing of the old children.
    if (!m_menuItemsHostOwner.get())
    {
        m_repeaterElementPreparedRevoker.revoke();
        m_repeaterElementClearingRevoker.revoke();
    }

    // Changing the factory clears the old children, so do it while the previous NavigationView still handles them.
    repeater.ItemTemplate(*(nvImpl->GetNavigationViewItemsFactory()));

    // Primary element setup happens in NavigationView. Replacing the revokers unhooks the previous NavigationView.
    m_repeaterElementPreparedRevoker = repeater.ElementPrepared(winrt::auto_revoke, { nvImpl,  &NavigationView::OnRepeaterElementPrepared });
    m_repeaterElementClearingRevoker = repeater.ElementClearing(winrt::auto_revoke, { nvImpl, &NavigationView::OnRepeaterElementClearing });
    m_menuItemsHostOwner = winrt::make_weak(navigationView);
}

void NavigationViewItem::OnLoaded(winrt::IInspectable const&, winrt::RoutedEventArgs const&)
{
    // If the NVI is not prepared in an ItemPresenter, it will not have reference to SplitView, so it is prepared here once
    // NavigationViewItemBase::OnLoaded() has set the NavigationView. This also runs again when the item is loaded in a new host
    // (for example moved between MenuItems, PaneFooter, Content or another NavigationView), so the SplitView subscriptions and
    // the closed compact state follow the new host. Re-preparing replaces the previous SplitView subscriptions.
    if (auto splitView = GetSplitView())
    {
        PrepNavigationViewItem(splitView);
        ReparentRepeater();
    }

    UpdateVisualStateForChevron();
}

void NavigationViewItem::UpdateRepeaterItemsSource()
{
    m_itemsSourceViewCollectionChangedRevoker.revoke();
    m_itemsSourceView.set(nullptr);
    if (!m_repeater && !GetNavigationView())
    {
        return;
    }

    winrt::ItemsSourceView items{ nullptr };
    if (auto repeater = m_repeater.get())
    {
        repeater.ItemsSource(GetChildrenSource());
        items = repeater.ItemsSourceView();
    }
    else if (MenuItemsSource())
    {
        // The revoker only holds the view weakly, so keep it alive while this unrealized item observes it.
        items = GetChildrenItemsSourceView();
        m_itemsSourceView.set(items);
    }

    if (items)
    {
        m_itemsSourceViewCollectionChangedRevoker = items.CollectionChanged(winrt::auto_revoke,
            [weakThis = winrt::weak_ref<winrt::NavigationViewItem>(*this)](const winrt::IInspectable& sender, const winrt::NotifyCollectionChangedEventArgs& args)
            {
                if (auto const item = weakThis.get())
                {
                    winrt::get_self<NavigationViewItem>(item)->OnItemsSourceViewChanged(sender, args);
                }
            });
    }

    UpdateNavigationViewForChildren();
}

winrt::IInspectable NavigationViewItem::GetChildrenSource()
{
    if (auto const menuItemsSource = MenuItemsSource())
    {
        return menuItemsSource;
    }
    return MenuItems().as<winrt::IInspectable>();
}

// A new view is used because a vector notification can arrive before the repeater's view updates its cached count.
winrt::ItemsSourceView NavigationViewItem::GetChildrenItemsSourceView()
{
    auto const itemsSource = GetChildrenSource();
    if (auto const itemsSourceView = itemsSource.try_as<winrt::ItemsSourceView>())
    {
        return itemsSourceView;
    }
    return winrt::ItemsSourceView(itemsSource);
}

bool NavigationViewItem::IsInNavigationViewMenu()
{
    if (auto const navigationView = GetNavigationView())
    {
        auto const navigationViewImpl = winrt::get_self<NavigationView>(navigationView);
        // A cleared container stays in its repeater until it is recycled, but its index is no longer valid.
        if (auto const parentRepeater = navigationViewImpl->GetParentItemsRepeaterForContainer(*this))
        {
            if (parentRepeater.GetElementIndex(*this) < 0)
            {
                return false;
            }
        }

        auto const indexPath = navigationViewImpl->GetIndexPathForContainer(*this);
        if (indexPath.GetSize() < 2)
        {
            return false;
        }
        for (int i = 0; i < indexPath.GetSize(); i++)
        {
            if (indexPath.GetAt(i) < 0)
            {
                return false;
            }
        }
        return true;
    }
    return false;
}

void NavigationViewItem::UpdateNavigationViewForChildren()
{
    if (!MenuItemsSource() && MenuItems().Size() == 0)
    {
        return;
    }

    if (auto const navigationView = GetNavigationView())
    {
        // Selecting during a collection notification can reset SelectionModel nodes whose handlers have not run yet,
        // including while the NavigationView is unloaded, so the scan always runs after the current notification.
        DispatcherQueue().TryEnqueue(
            winrt::DispatcherQueuePriority::Low,
            winrt::DispatcherQueueHandler([weakThis = winrt::weak_ref<winrt::NavigationViewItem>(*this)]()
            {
                if (auto const item = weakThis.get())
                {
                    winrt::get_self<NavigationViewItem>(item)->SelectPreselectedChildren();
                }
            }));
        SetNavigationViewParentForItems(GetChildrenSource(), navigationView);
    }
}

void NavigationViewItem::SelectPreselectedChildren()
{
    for (auto const& item : GetMenuItems(GetChildrenSource()))
    {
        if (auto const child = item.try_as<winrt::NavigationViewItem>())
        {
            // Resolving this item's index path can walk the whole menu, so only do it when a child is preselected.
            if (child.IsSelected())
            {
                if (IsInNavigationViewMenu())
                {
                    auto const navigationView = GetNavigationView();
                    winrt::get_self<NavigationView>(navigationView)->UpdateSelectedItemFromMenuItems(GetChildrenItemsSourceView(), navigationView.SelectedItem() != nullptr);
                }
                return;
            }
        }
    }
}

void NavigationViewItem::OnItemsSourceViewChanged(const winrt::IInspectable& /*sender*/, const winrt::NotifyCollectionChangedEventArgs& /*args*/)
{
    UpdateNavigationViewForChildren();
    OnChildrenChanged(true /*isCollectionChange*/);
}
 
winrt::UIElement NavigationViewItem::GetSelectionIndicator() const
{
    auto selectIndicator = m_helper.GetSelectionIndicator(); 
    if (auto presenter = GetPresenter())
    {
        selectIndicator = presenter->GetSelectionIndicator();
    }
    return selectIndicator;
}

void NavigationViewItem::OnSplitViewPropertyChanged(const winrt::DependencyObject& /*sender*/, const winrt::DependencyProperty& args)
{
    if (args == winrt::SplitView::CompactPaneLengthProperty())
    {
        UpdateCompactPaneLength();
        UpdateVisualStateNoTransition();
    }
    else if (args == winrt::SplitView::IsPaneOpenProperty() ||
        args == winrt::SplitView::DisplayModeProperty())
    {
        UpdateIsClosedCompact();
        ReparentRepeater();
        HandleExpansionStateMemory();
    }
}

void NavigationViewItem::UpdateCompactPaneLength()
{
    if (const auto splitView = GetSplitView())
    {
        SetValue(s_CompactPaneLengthProperty, winrt::PropertyValue::CreateDouble(splitView.CompactPaneLength()));

        // Only update when on left. The presenter only stores the value in its template settings, so it does not need
        // its template yet: GetPresenter() would apply it, and before the item's visual state sets the presenter's style
        // that builds a throwaway default ContentControl template (parsed from a XAML string).
        if (const auto presenter = m_navigationViewItemPresenter.get())
        {
            winrt::get_self<NavigationViewItemPresenter>(presenter)->UpdateCompactPaneLength(splitView.CompactPaneLength(), IsOnLeftNav());
        }
    }
}

void NavigationViewItem::UpdateIsClosedCompact()
{
    if (const auto splitView = GetSplitView())
    {
        // Check if the pane is closed and if the splitview is in either compact mode.
        m_isClosedCompact = !splitView.IsPaneOpen()
            && (splitView.DisplayMode() == winrt::SplitViewDisplayMode::CompactOverlay || splitView.DisplayMode() == winrt::SplitViewDisplayMode::CompactInline);

        UpdateVisualState(true /*useTransitions*/);
    }
}

// NavigationView needs to force collapse top level items when the pane closes.
// This is done to avoid a compact state with children showing.
// This is done in a way that allows the control to restore the expanded
// state when the pane is opened again.
void NavigationViewItem::HandleExpansionStateMemory()
{
    if (IsTopLevelItem())
    {
        if (const auto splitView = GetSplitView())
        {
            if (splitView.IsPaneOpen())
            {
                RestoreExpandedState();
            }
            else
            {
                ForceCollapse();
            }
        }
    }
}

void NavigationViewItem::UpdateNavigationViewItemToolTip()
{
    auto toolTipContent = winrt::ToolTipService::GetToolTip(*this);
    
    // no custom tooltip, then use suggested tooltip
    if (!toolTipContent || toolTipContent == m_suggestedToolTipContent.get())
    {
        if (ShouldEnableToolTip())
        {
            // Don't SetToolTip with the same parameter because it close/re-open the ToolTip
            if (toolTipContent != m_suggestedToolTipContent.get())
            {
                winrt::ToolTipService::SetToolTip(*this, m_suggestedToolTipContent.get());
            }
        }
        else
        {
            winrt::ToolTipService::SetToolTip(*this, nullptr);
        }
    }
}

void NavigationViewItem::SuggestedToolTipChanged(winrt::IInspectable const& newContent)
{
    auto potentialString = newContent.try_as<winrt::IPropertyValue>();
    const bool validStringableToolTip = potentialString
        && potentialString.Type() == winrt::PropertyType::String
        && !potentialString.GetString().empty();
    
    winrt::IInspectable newToolTipContent{ nullptr };
    if (validStringableToolTip)
    {
        newToolTipContent = newContent;
    }

    // Both customer and NavigationViewItem can update ToolTipContent by winrt::ToolTipService::SetToolTip or XAML
    // If the ToolTipContent is not the same as m_suggestedToolTipContent, then it's set by customer.
    // Customer's ToolTip take high priority, and we never override Customer's ToolTip.
    auto toolTipContent = winrt::ToolTipService::GetToolTip(*this);
    if (auto oldToolTipContent = m_suggestedToolTipContent.get())
    {
        if (oldToolTipContent == toolTipContent)
        {
            winrt::ToolTipService::SetToolTip(*this, nullptr);
        }
    }

    m_suggestedToolTipContent.set(newToolTipContent);
}

void NavigationViewItem::OnIsExpandedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    m_restoreToExpandedState = false;
    
    if (winrt::AutomationPeer peer = winrt::FrameworkElementAutomationPeer::FromElement(*this))
    {
        auto navViewItemPeer = peer.as<winrt::NavigationViewItemAutomationPeer>();
        winrt::get_self<NavigationViewItemAutomationPeer>(navViewItemPeer)->RaiseExpandCollapseAutomationEvent(
            IsExpanded() ?
                winrt::ExpandCollapseState::Expanded :
                winrt::ExpandCollapseState::Collapsed
        );
    }
    UpdateVisualState(true);
}

void NavigationViewItem::OnIconPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateVisualStateNoTransition();
    InvalidateTopNavigationItemWidth();
}

void NavigationViewItem::OnInfoBadgePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateVisualStateForInfoBadge();
    InvalidateTopNavigationItemWidth();
}

void NavigationViewItem::OnMenuItemsVectorChanged(const winrt::Collections::IObservableVector<winrt::IInspectable>& sender, const winrt::Collections::IVectorChangedEventArgs& args)
{
    LoadElementsForDisplayingChildren();
    UpdateRepeaterItemsSource();
    OnChildrenChanged(true /*isCollectionChange*/);
}

void NavigationViewItem::OnMenuItemsPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    m_menuItemsVectorChangedRevoker.revoke();
    if (auto menuItemsVector = MenuItems())
    {
        if (auto menuItemsObservableVector = menuItemsVector.as<winrt::IObservableVector<winrt::IInspectable>>())
        {
            m_menuItemsVectorChangedRevoker = menuItemsObservableVector.VectorChanged(winrt::auto_revoke, { this, &NavigationViewItem::OnMenuItemsVectorChanged });
        }

        if (menuItemsVector.Size() > 0)
        {
            LoadElementsForDisplayingChildren();
        }
    }
    
    UpdateRepeaterItemsSource();
    OnChildrenChanged(false /*isCollectionChange*/);
}

void NavigationViewItem::OnMenuItemsSourcePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    LoadElementsForDisplayingChildren();
    UpdateRepeaterItemsSource();
    OnChildrenChanged(false /*isCollectionChange*/);
}

void NavigationViewItem::OnHasUnrealizedChildrenPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    LoadElementsForDisplayingChildren();
    UpdateRepeaterItemsSource();
    OnChildrenChanged(false /*isCollectionChange*/);
}

void NavigationViewItem::ShowSelectionIndicator(bool visible)
{
    if (auto const selectionIndicator = GetSelectionIndicator())
    {
        selectionIndicator.Opacity(visible ? 1.0 : 0.0);
    }
}

void NavigationViewItem::UpdateVisualStateForIconAndContent(bool showIcon, bool showContent)
{
    if (auto const presenter = m_navigationViewItemPresenter.get())
    {
        auto stateName = showIcon ? (showContent ? L"IconOnLeft" : L"IconOnly") : L"ContentOnly";
        winrt::VisualStateManager::GoToState(presenter, stateName, false /*useTransitions*/);
    }
}

void NavigationViewItem::UpdateVisualStateForInfoBadge()
{
    if (auto const presenter = m_navigationViewItemPresenter.get())
    {
        auto stateName = ShouldShowInfoBadge() ? L"InfoBadgeVisible" : L"InfoBadgeCollapsed";
        winrt::VisualStateManager::GoToState(presenter, stateName, false /*useTransitions*/);
    }
}

void NavigationViewItem::UpdateVisualStateForClosedCompact()
{
    if (const auto presenter = GetPresenter())
    {
        // Items placed directly in PaneFooter or PaneCustomContent are not prepared by a NavigationView-owned
        // repeater, so IsTopLevelItem() is never set for them. They are still shown at the root level of the pane
        // and need the same closed compact layout as top-level menu items, otherwise the icon gets clipped.
        bool isRootLevelItem = IsTopLevelItem();
        if (!isRootLevelItem && m_isClosedCompact && !IsInNavigationViewOwnedRepeater())
        {
            if (auto const nvImpl = TryGetSelf<NavigationView>(GetNavigationView()))
            {
                isRootLevelItem = nvImpl->IsInLeftPaneFooterOrCustomContent(*this);
            }
        }
        presenter->UpdateClosedCompactVisualState(isRootLevelItem, m_isClosedCompact);
    }
}

void NavigationViewItem::UpdateVisualStateForNavigationViewPositionChange()
{
    const auto position = Position();
    auto stateName = c_OnLeftNavigation;

    bool handled = false;

    switch (position)
    {
    case NavigationViewRepeaterPosition::LeftNav:
    case NavigationViewRepeaterPosition::LeftFooter:
        if (winrt::Application::Current().FocusVisualKind() == winrt::FocusVisualKind::Reveal)
        {
            if (winrt::VisualStateManager::GoToState(*this, c_OnLeftNavigationReveal, false /*useTransitions*/))
            {
                handled = true;
            }
        }
        break;
    case NavigationViewRepeaterPosition::TopPrimary:
    case NavigationViewRepeaterPosition::TopFooter:
        stateName = c_OnTopNavigationPrimary;
        m_restoreToExpandedState = false;
        if (winrt::Application::Current().FocusVisualKind() == winrt::FocusVisualKind::Reveal)
        {
            // OnTopNavigationPrimaryReveal is introduced in RS6 and only in the V1 style.
            // Fallback to c_OnTopNavigationPrimary for other styles.
            if (winrt::VisualStateManager::GoToState(*this, c_OnTopNavigationPrimaryReveal, false /*useTransitions*/))
            {
                handled = true;
            }
        }
        break;
    case NavigationViewRepeaterPosition::TopOverflow:
        stateName = c_OnTopNavigationOverflow;
        m_restoreToExpandedState = false;
        break;
    }

    if (!handled)
    {
        winrt::VisualStateManager::GoToState(*this, stateName, false /*useTransitions*/);
    }
}

void NavigationViewItem::UpdateVisualStateForKeyboardFocusedState()
{
    auto focusState = L"KeyboardNormal";
    if (m_hasKeyboardFocus)
    {
        focusState = L"KeyboardFocused";
    }

    winrt::VisualStateManager::GoToState(*this, focusState, false /*useTransitions*/);
}

void NavigationViewItem::UpdateVisualStateForToolTip()
{
    // Since RS5, ToolTip apply to NavigationViewItem directly to make Keyboard focus has tooltip too.
    // If ToolTip TemplatePart is detected, fallback to old logic and apply ToolTip on TemplatePart.
    if (auto toolTip = m_toolTip.get())
    {
        const auto shouldEnableToolTip = ShouldEnableToolTip();
        auto toolTipContent = m_suggestedToolTipContent.get();
        if (shouldEnableToolTip && toolTipContent)
        {
            toolTip.Content(toolTipContent);
            toolTip.IsEnabled(true);
        }
        else
        {
            toolTip.Content(nullptr);
            toolTip.IsEnabled(false);
        }
    }
    else
    {
        UpdateNavigationViewItemToolTip();
    }
}

void NavigationViewItem::UpdateVisualStateForPointer()
{
    const auto isEnabled = IsEnabled();
    const auto enabledStateValue = isEnabled ? c_enabled : c_disabled;
    // DisabledStates and CommonStates
    const auto selectedStateValue = [this, isEnabled, isSelected = IsSelected()]()
    {
        if (isEnabled)
        {
            if (isSelected)
            {
                if (m_isPressed)
                {
                    return c_pressedSelected;
                }
                else if (m_isPointerOver)
                {
                    return c_pointerOverSelected;
                }
                else
                {
                    return c_selected;
                }
            }
            else if (m_isPointerOver)
            {
                if (m_isPressed)
                {
                    return c_pressed;
                }
                else
                {
                    return c_pointerOver;
                }
            }
            else if (m_isPressed)
            {
                return c_pressed;
            }
        }
        else
        {
            if (isSelected)
            {
                return c_selected;
            }
        }
        return c_normal;
    }();

    // There are scenarios where the presenter may not exist.
    // For example, the top nav settings item. In that case,
    // update the states for the item itself.
    if (auto const presenter = m_navigationViewItemPresenter.get())
    {
        winrt::VisualStateManager::GoToState(presenter, enabledStateValue, true);
        winrt::VisualStateManager::GoToState(presenter, selectedStateValue, true);
    }
    else
    {
        winrt::VisualStateManager::GoToState(*this, enabledStateValue, true);
        winrt::VisualStateManager::GoToState(*this, selectedStateValue, true);
    }
}

void NavigationViewItem::UpdateVisualState(bool useTransitions)
{
    if (!m_appliedTemplate)
        return;

    UpdateVisualStateForPointer();

    UpdateVisualStateForNavigationViewPositionChange();

    const bool shouldShowIcon = ShouldShowIcon();
    const bool shouldShowContent = ShouldShowContent();
  
    if (IsOnLeftNav())
    {
        if (auto const presenter = m_navigationViewItemPresenter.get())
        {
            // Backward Compatibility with RS4-, new implementation prefer IconOnLeft/IconOnly/ContentOnly
            winrt::VisualStateManager::GoToState(presenter, shouldShowIcon ? L"IconVisible" : L"IconCollapsed", useTransitions);
        }

        UpdateVisualStateForClosedCompact();
    } 
   
    UpdateVisualStateForToolTip();

    UpdateVisualStateForIconAndContent(shouldShowIcon, shouldShowContent);

    UpdateVisualStateForInfoBadge();

    // visual state for focus state. top navigation use it to provide different visual for selected and selected+focused
    UpdateVisualStateForKeyboardFocusedState();

    UpdateVisualStateForChevron();
}

void NavigationViewItem::UpdateVisualStateForChevron()
{
    if (auto const presenter = m_navigationViewItemPresenter.get())
    {
        enum class PointerStateValue{ Normal, PointerOver, Pressed };
        enum class ChevronStateValue { ChevronHidden, ChevronVisibleOpen, ChevronVisibleClosed };
        const auto pointerStateValue = [this, isEnabled = IsEnabled(), isSelected = IsSelected()]()
        {
            if (isEnabled)
            {
                if (m_isPointerOver)
                {
                    if (m_isPressed)
                    {
                        return PointerStateValue::Pressed; //Pressed
                    }
                    else
                    {
                        return PointerStateValue::PointerOver; //PointerOver
                    }
                }
                else if (m_isPressed)
                {
                    return PointerStateValue::Pressed; //Pressed
                }
            }
            return PointerStateValue::Normal; //Normal
        }();
        auto const chevronState = HasChildren() && !(m_isClosedCompact && ShouldRepeaterShowInFlyout()) ? (IsExpanded() ? ChevronStateValue::ChevronVisibleOpen : ChevronStateValue::ChevronVisibleClosed) : ChevronStateValue::ChevronHidden;

        auto const pointerChevronState = [this, pointerStateValue, chevronState]() {
            // This Visual State Group will load the chevron in the PointerOver & Pressed states even if it is hidden.
            // In order to avoid loading the chevron when we don't need it, only execute this if we can confirm chevron is needed.
            if (m_hasHadChildren)
            {
                if (chevronState == ChevronStateValue::ChevronHidden)
                {
                    if (pointerStateValue == PointerStateValue::Normal)
                    {
                        return c_normalChevronHidden;
                    }
                    else if (pointerStateValue == PointerStateValue::PointerOver)
                    {
                        return c_pointerOverChevronHidden;
                    }
                    else if (pointerStateValue == PointerStateValue::Pressed)
                    {
                        return c_pressedChevronHidden;
                    }
                }
                else if (chevronState == ChevronStateValue::ChevronVisibleOpen)
                {
                    if (pointerStateValue == PointerStateValue::Normal)
                    {
                        return c_normalChevronVisibleOpen;
                    }
                    else if (pointerStateValue == PointerStateValue::PointerOver)
                    {
                        return c_pointerOverChevronVisibleOpen;
                    }
                    else if (pointerStateValue == PointerStateValue::Pressed)
                    {
                        return c_pressedChevronVisibleOpen;
                    }
                }
                else if (chevronState == ChevronStateValue::ChevronVisibleClosed)
                {
                    if (pointerStateValue == PointerStateValue::Normal)
                    {
                        return c_normalChevronVisibleClosed;
                    }
                    else if (pointerStateValue == PointerStateValue::PointerOver)
                    {
                        return c_pointerOverChevronVisibleClosed;
                    }
                    else if (pointerStateValue == PointerStateValue::Pressed)
                    {
                        return c_pressedChevronVisibleClosed;
                    }
                }
            }
            return c_normalChevronHidden;
        }();

        // Go to the appropriate pointerChevronState
        winrt::VisualStateManager::GoToState(presenter, pointerChevronState, true);

        // Go to the appropriate chevronState
        if (chevronState == ChevronStateValue::ChevronHidden)
        {
            winrt::VisualStateManager::GoToState(presenter, c_chevronHidden, true);
        }
        else if (chevronState == ChevronStateValue::ChevronVisibleOpen)
        {
            winrt::VisualStateManager::GoToState(presenter, c_chevronVisibleOpen, true);
        }
        else if (chevronState == ChevronStateValue::ChevronVisibleClosed)
        {
            winrt::VisualStateManager::GoToState(presenter, c_chevronVisibleClosed, true);
        }
    }
}

void NavigationViewItem::OnChildrenChanged(bool isCollectionChange)
{
    UpdateVisualStateForChevron();
    InvalidateTopNavigationItemWidth(isCollectionChange);
}

void NavigationViewItem::InvalidateTopNavigationItemWidth(bool isCollectionChange)
{
    if (m_appliedTemplate && !IsOnLeftNav())
    {
        if (auto navView = GetNavigationView())
        {
            const auto navViewImpl = winrt::get_self<NavigationView>(navView);
            // Ignore property changes caused by recycling a data-templated container.
            if (isCollectionChange || IsInNavigationViewOwnedRepeater() ||
                navViewImpl->GetTopDataProvider().IndexOf(*this) != -1)
            {
                // Overflow items are not measured by UpdateTopNavigationWidthCache.
                navViewImpl->TopNavigationViewItemContentChanged(true /*forceInvalidateWidthCache*/);
            }
        }
    }
}

bool NavigationViewItem::HasChildren()
{
    return (MenuItems() != nullptr && MenuItems().Size() > 0) || 
           (MenuItemsSource() != nullptr && 
            m_repeater != nullptr &&
            m_repeater.get().ItemsSourceView() != nullptr && 
            m_repeater.get().ItemsSourceView().Count() > 0) || 
            HasUnrealizedChildren();
}

bool NavigationViewItem::HasPotentialChildren()
{
    return (MenuItems() != nullptr && MenuItems().Size() > 0) || 
            MenuItemsSource() != nullptr || 
            HasUnrealizedChildren();
}

bool NavigationViewItem::ShouldShowIcon()
{
    return static_cast<bool>(Icon());
}

bool NavigationViewItem::ShouldShowInfoBadge()
{
    return static_cast<bool>(InfoBadge());
}

bool NavigationViewItem::ShouldEnableToolTip() const
{
    // We may enable Tooltip for IconOnly in the future, but not now
    return IsOnLeftNav() && m_isClosedCompact;
}

bool NavigationViewItem::ShouldShowContent()
{
    return static_cast<bool>(Content());
}

bool NavigationViewItem::IsOnLeftNav() const
{
    auto const position = Position();
    return position == NavigationViewRepeaterPosition::LeftNav || position == NavigationViewRepeaterPosition::LeftFooter;
}

bool NavigationViewItem::IsOnTopPrimary() const
{
    bool isPaneDisplayModeTop = true;
    if (const auto navigationView = GetNavigationView())
    {
        // There is a delay between the NavigationViewPaneDisplayMode update and the 
        // position property of NavigationViewItem being updated. This function gets called
        // in that delay period, so we need to check the PaneDisplayMode as further verification
        // of whether we are in Top mode or switching away from it.
        isPaneDisplayModeTop = navigationView.PaneDisplayMode() == winrt::NavigationViewPaneDisplayMode::Top;
    }
    return Position() == NavigationViewRepeaterPosition::TopPrimary && isPaneDisplayModeTop;
}

winrt::UIElement const NavigationViewItem::GetPresenterOrItem() const
{
    if (auto const presenter = m_navigationViewItemPresenter.get())
    {
        return presenter.try_as<winrt::UIElement>();
    }
    else
    {
        return this->try_as<winrt::UIElement>();
    }
}

NavigationViewItemPresenter* NavigationViewItem::GetPresenter() const
{
    NavigationViewItemPresenter* presenter = nullptr;
    if (m_navigationViewItemPresenter)
    {
        presenter = winrt::get_self<NavigationViewItemPresenter>(m_navigationViewItemPresenter.get());
        presenter->ApplyTemplate();
    }
    return presenter;
}

void NavigationViewItem::ShowHideChildren()
{
    if (auto const repeater = m_repeater.get())
    {
        const bool shouldShowChildren = IsExpanded();
        const auto visibility = shouldShowChildren ? winrt::Visibility::Visible : winrt::Visibility::Collapsed;
        repeater.Visibility(visibility);

        if (ShouldRepeaterShowInFlyout())
        {
            if (shouldShowChildren)
            {
                // Verify that repeater is parented correctly
                if (!m_isRepeaterParentedToFlyout)
                {
                    ReparentRepeater();
                }

                // There seems to be a race condition happening which sometimes
                // prevents the opening of the flyout. Queue callback as a workaround.
                SharedHelpers::QueueCallbackForCompositionRendering(
                    [strongThis = get_strong(), this]()
                {
                    // Item may have collapsed, left flyout mode, or been recycled since this was queued.
                    if (IsExpanded() && ShouldRepeaterShowInFlyout() && m_rootGrid.get() &&
                        winrt::FlyoutBase::GetAttachedFlyout(m_rootGrid.get()))
                    {
                        winrt::FlyoutBase::ShowAttachedFlyout(m_rootGrid.get());
                    }
                    else if (g_IsTelemetryProviderEnabled)
                    {
                        [[gsl::suppress("con.4")]] TraceLoggingWrite(
                            g_hTelemetryProvider,
                            "NavigationViewItem_SkippedDeferredFlyoutShow",
                            TraceLoggingDescription("Deferred flyout show skipped because item state changed before the render callback ran"),
                            TraceLoggingBoolean(IsExpanded(), "IsExpanded"),
                            TraceLoggingBoolean(ShouldRepeaterShowInFlyout(), "ShouldRepeaterShowInFlyout"),
                            TraceLoggingBoolean(m_rootGrid.get() && winrt::FlyoutBase::GetAttachedFlyout(m_rootGrid.get()) != nullptr, "HasAttachedFlyout"),
                            TelemetryPrivacyDataTag(PDT_ProductAndServicePerformance),
                            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES));
                    }
                });
            }
            else
            {
                if (auto const flyout = winrt::FlyoutBase::GetAttachedFlyout(m_rootGrid.get()))
                {
                    flyout.Hide();
                }
            }
        }
    }
}

void NavigationViewItem::ForceCollapse()
{
    if (IsExpanded())
    {
        IsExpanded(false);
        m_restoreToExpandedState = true;
    }
}

void NavigationViewItem::RestoreExpandedState()
{
    if (m_restoreToExpandedState)
    {
        IsExpanded(true);
        m_restoreToExpandedState = false;
    }
}

void NavigationViewItem::ReparentRepeater()
{
    if (HasChildren())
    {
        if (auto const repeater = m_repeater.get())
        {
            if (ShouldRepeaterShowInFlyout() && !m_isRepeaterParentedToFlyout)
            {
                // Reparent repeater to flyout
                // TODO: Replace removeatend with something more specific
                m_rootGrid.get().Children().RemoveAtEnd();
                m_flyoutContentGrid.get().Children().Append(repeater);
                m_isRepeaterParentedToFlyout = true;

                PropagateDepthToChildren(0);
            }
            else if (!ShouldRepeaterShowInFlyout() && m_isRepeaterParentedToFlyout)
            {
                m_flyoutContentGrid.get().Children().RemoveAtEnd();
                m_rootGrid.get().Children().Append(repeater);
                m_isRepeaterParentedToFlyout = false;

                PropagateDepthToChildren(1);
            }
        }
    }
}

bool NavigationViewItem::ShouldRepeaterShowInFlyout() const
{
    return (m_isClosedCompact && IsTopLevelItem()) || IsOnTopPrimary();
}

bool NavigationViewItem::IsRepeaterVisible() const
{
    if (auto const repeater = m_repeater.get())
    {
        return repeater.Visibility() == winrt::Visibility::Visible;
    }
    return false;
}

void NavigationViewItem::UpdateItemIndentation()
{
    // Update item indentation based on its depth
    if (auto const presenter = m_navigationViewItemPresenter.get())
    {
        const auto newLeftMargin = Depth() * c_itemIndentation;
        winrt::get_self<NavigationViewItemPresenter>(presenter)->UpdateContentLeftIndentation(static_cast<double>(newLeftMargin));
    }
}

void NavigationViewItem::PropagateDepthToChildren(int depth)
{
    if (auto const repeater = m_repeater.get())
    {
        auto itemsCount = repeater.ItemsSourceView().Count();
        for (int index = 0; index < itemsCount; index++)
        {
            if (auto const element = repeater.TryGetElement(index))
            {
                if (auto const nvib = element.try_as<winrt::NavigationViewItemBase>())
                {
                    winrt::get_self<NavigationViewItemBase>(nvib)->Depth(depth);
                }
            }
        }
    }
}

void NavigationViewItem::OnExpandCollapseChevronPointerReleased()
{
    IsExpanded(!IsExpanded());
}

void NavigationViewItem::OnFlyoutClosing(const winrt::IInspectable& sender, const winrt::FlyoutBaseClosingEventArgs& args)
{
    IsExpanded(false);
}

// IUIElement / IUIElementOverridesHelper
winrt::AutomationPeer NavigationViewItem::OnCreateAutomationPeer()
{
    return winrt::make<NavigationViewItemAutomationPeer>(*this);
}

// IContentControlOverrides / IContentControlOverridesHelper
void NavigationViewItem::OnContentChanged(winrt::IInspectable const& oldContent, winrt::IInspectable const& newContent)
{
    NavigationViewItemBase::OnContentChanged(oldContent, newContent);
    SuggestedToolTipChanged(newContent);
    UpdateVisualStateNoTransition();

    InvalidateTopNavigationItemWidth();
}

void NavigationViewItem::OnGotFocus(winrt::RoutedEventArgs const& e)
{
    NavigationViewItemBase::OnGotFocus(e);
    auto originalSource = e.OriginalSource().try_as<winrt::Control>();
    if (originalSource)
    {
        // It's used to support bluebar have difference appearance between focused and focused+selection. 
        // For example, we can move the SelectionIndicator 3px up when focused and selected to make sure focus rectange doesn't override SelectionIndicator. 
        // If it's a pointer or programatic, no focus rectangle, so no action
        const auto focusState = originalSource.FocusState();
        if (focusState == winrt::FocusState::Keyboard)
        {
            m_hasKeyboardFocus = true;
            UpdateVisualStateNoTransition();
        }
    }
}

void NavigationViewItem::OnLostFocus(winrt::RoutedEventArgs const& e)
{
    NavigationViewItemBase::OnLostFocus(e);
    if (m_hasKeyboardFocus)
    {
        m_hasKeyboardFocus = false;
        UpdateVisualStateNoTransition();
    }
}

void NavigationViewItem::ResetTrackedPointerId()
{
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    m_trackedPointerId = 0;
}

void NavigationViewItem::ReleaseCapturedPointer()
{
    if (m_capturedPointer)
    {
        const auto pointer = m_capturedPointer;
        // Release on the element that captured; a retemplate may have replaced the presenter.
        const auto owner = m_captureOwner.get();
        // Capture loss calls application code synchronously. Consume our bookkeeping first.
        if (m_captureOwnerIsItem)
        {
            ResetTrackedPointerId();
        }
        m_capturedPointer = nullptr;
        m_captureOwner = nullptr;
        m_captureOwnerIsItem = false;
        if (owner)
        {
            owner.ReleasePointerCapture(pointer);
        }
    }
}

bool NavigationViewItem::ItemHoldsCapturedPointer()
{
    if (m_captureOwnerIsItem && m_capturedPointer)
    {
        if (const auto captures = PointerCaptures())
        {
            const auto pointerId = m_capturedPointer.PointerId();
            for (const auto& capture : captures)
            {
                if (capture.PointerId() == pointerId)
                {
                    return true;
                }
            }
        }
    }
    return false;
}

// Returns False when the provided pointer Id matches the currently tracked Id.
// When there is no currently tracked Id, sets the tracked Id to the provided Id and returns False.
// Returns True when the provided pointer Id does not match the currently tracked Id.
bool NavigationViewItem::IgnorePointerId(const winrt::PointerRoutedEventArgs& args)
{
    uint32_t pointerId = args.Pointer().PointerId();

    if (m_trackedPointerId == 0)
    {
        m_trackedPointerId = pointerId;
    }
    else if (m_trackedPointerId != pointerId)
    {
        return true;
    }
    return false;
}

void NavigationViewItem::OnPresenterPointerPressed(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    const auto lifetime = get_strong();
    const bool ignorePointerId = IgnorePointerId(args);
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH_INT, METH_NAME, this, ignorePointerId);
    const auto pointerDeviceType = args.Pointer().PointerDeviceType();
    if (ignorePointerId)
    {
        // FUTURE: Remove this workaround, which always switches to a new Touch or Pen input
        //         in case a previous touch/input got lost due to a missing PointerCaptureLost event.
        if (
            pointerDeviceType == winrt::PointerDeviceType::Touch ||
            pointerDeviceType == winrt::PointerDeviceType::Pen)
        {
            m_isPressed = false;
            m_isPointerOver = false;
            m_isItemDragCandidate = false;

            ResetTrackedPointerId();
            const auto presenterBeforeRelease = GetPresenterOrItem();
            ReleaseCapturedPointer();
            // Our capture-lost handlers ignore the release because the bookkeeping is already consumed,
            // so end the replaced press visually here, before any early return below.
            UpdateVisualState(true);

            // The release ran application PointerCaptureLost handlers. Don't accept the new press on an
            // item they disabled or retemplated; also keep the CanDrag helper later in the route from arming.
            if (!IsEnabled() || GetPresenterOrItem() != presenterBeforeRelease)
            {
                args.Handled(true);
                return;
            }

            // Another interaction began during the callout.
            if (m_isPressed || m_capturedPointer || m_trackedPointerId != 0)
            {
                return;
            }
        }
        else
        {
            return;
        }
    }

    auto pointerProperties = args.GetCurrentPoint(*this).Properties();
    if (!pointerProperties.IsLeftButtonPressed())
    {
        // We are only interested in the primary action of the pointer device 
        // (e.g. left click of a mouse)
		// Despite the name, IsLeftButtonPressed covers the primary action regardless of device.
        return;
    }

    MUX_ASSERT(!m_isPressed);
    MUX_ASSERT(!m_capturedPointer);

    m_isPressed = true;
    m_isItemDragCandidate = false;

    auto pointer = args.Pointer();
    auto presenter = GetPresenterOrItem();

    MUX_ASSERT(presenter);

    // Capture is exclusive, but repeated capture on the same element succeeds.
    // The automatic drag helper captures the CanDrag owner, not its presenter.
    const bool captureOnItem = CanDrag() &&
        (pointerDeviceType == winrt::PointerDeviceType::Mouse || pointerDeviceType == winrt::PointerDeviceType::Pen);
    const auto owner = captureOnItem ? this->try_as<winrt::UIElement>() : presenter;
    if (owner.CapturePointer(pointer))
    {
        m_capturedPointer = pointer;
        m_captureOwner = winrt::make_weak(owner);
        m_captureOwnerIsItem = captureOnItem;
        m_isItemDragCandidate = captureOnItem;
    }

    UpdateVisualState(true);
}

void NavigationViewItem::OnPresenterPointerReleased(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    const auto lifetime = get_strong();
    const bool ignorePointerId = IgnorePointerId(args);
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH_INT_INT, METH_NAME, this, ignorePointerId, m_isPressed);
    if (ignorePointerId)
    {
        return;
    }

    if (m_isPressed)
    {
        m_isPressed = false;
        m_isItemDragCandidate = false;
        const auto capturedPointer = m_capturedPointer;
        const bool isPointerInBounds = !IsOutOfControlBounds(args.GetCurrentPoint(*this).Position());
        if (m_captureOwnerIsItem)
        {
            // Item capture suppressed the presenter's PointerExited. Hover follows the presenter's hit area,
            // which is smaller than the item when TopNavigationViewItemMargin is set; invocation uses the item.
            m_isPointerOver = IsPointerOverPresenter(args);
        }

        if (isPointerInBounds && IsInNavigationViewOwnedRepeater())
        {
            if (auto nvImpl = TryGetSelf<NavigationView>(GetNavigationView()))
            {
                nvImpl->OnNavigationViewItemClicked(*this);
                args.Handled(true);
            }
        }

        // An invocation handler may retemplate the item or begin a new interaction.
        if (m_capturedPointer == capturedPointer)
        {
            ReleaseCapturedPointer();
        }

        UpdateVisualState(true);
    }
}

void NavigationViewItem::OnPresenterPointerEntered(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    ProcessPointerOver(args);
}

void NavigationViewItem::OnPresenterPointerMoved(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    ProcessPointerOver(args);
}

void NavigationViewItem::OnPresenterPointerExited(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    const bool ignorePointerId = IgnorePointerId(args);
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH_INT_INT, METH_NAME, this, ignorePointerId, !!m_capturedPointer);
    if (ignorePointerId)
    {
        return;
    }

    m_isPointerOver = false;

    if (!m_capturedPointer)
    {
        ResetTrackedPointerId();
    }

    UpdateVisualState(true);
}

void NavigationViewItem::OnPresenterPointerCanceled(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    ProcessPointerCanceled(args);
}

void NavigationViewItem::OnPresenterPointerCaptureLost(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    ProcessPointerCanceled(args);
}

void NavigationViewItem::OnItemPointerReleased(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args)
{
    if (m_captureOwnerIsItem && m_capturedPointer && m_capturedPointer.PointerId() == args.Pointer().PointerId())
    {
        OnPresenterPointerReleased(sender, args);
    }
}

void NavigationViewItem::OnItemPointerCanceled(const winrt::IInspectable&, const winrt::PointerRoutedEventArgs& args)
{
    if (m_captureOwnerIsItem && m_capturedPointer && m_capturedPointer.PointerId() == args.Pointer().PointerId())
    {
        ProcessPointerCanceled(args);
    }
}

void NavigationViewItem::OnDragStarting(const winrt::UIElement&, const winrt::DragStartingEventArgs&)
{
    // The mouse drag helper releases capture before StartDragAsync, and that capture loss already
    // cleared the capture bookkeeping while keeping hover. The candidate flag survives it.
    if (m_captureOwnerIsItem || m_isItemDragCandidate)
    {
        m_isItemDragCandidate = false;
        m_isPressed = false;
        // The system drag loop delivers no PointerExited, so a hover state entered now could
        // outlive the drag. The next pointer move over the item restores it.
        m_isPointerOver = false;
        ResetTrackedPointerId();
        UpdateVisualState(true);
        // Pen release can omit PointerCaptureLost. DragStarting is a terminal path too.
        ReleaseCapturedPointer();
    }
}

void NavigationViewItem::CancelItemOwnedInteraction()
{
    m_isItemDragCandidate = false;
    if (m_captureOwnerIsItem)
    {
        m_isPressed = false;
        m_isPointerOver = false;
        ResetTrackedPointerId();
        ReleaseCapturedPointer();
        UpdateVisualState(true);
    }
}

void NavigationViewItem::OnIsEnabledPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    if (!IsEnabled())
    {
        CancelItemOwnedInteraction();
    }
}

void NavigationViewItem::OnUnloaded(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    // Leaving the tree drops the item's capture. Unloaded is raised asynchronously, so a press
    // that started after the item was re-added still holds capture and must survive.
    if (!ItemHoldsCapturedPointer())
    {
        CancelItemOwnedInteraction();
    }
}

void NavigationViewItem::OnIsEnabledChanged(const winrt::IInspectable&, const winrt::DependencyPropertyChangedEventArgs&)
{
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (!IsEnabled())
    {
        m_isPressed = false;
        m_isPointerOver = false;
        m_isItemDragCandidate = false;

        ResetTrackedPointerId();
        ReleaseCapturedPointer();
    }

    UpdateVisualState(true);
}

void NavigationViewItem::RotateExpandCollapseChevron(bool isExpanded)
{
    if (auto presenter = GetPresenter())
    {
        presenter->RotateExpandCollapseChevron(isExpanded);
    }
}

void NavigationViewItem::ProcessPointerCanceled(const winrt::PointerRoutedEventArgs& args)
{
    const bool ignorePointerId = IgnorePointerId(args);
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH_INT, METH_NAME, this, ignorePointerId);
    if (ignorePointerId)
    {
        return;
    }

    m_isPressed = false;
    // m_isPointerOver should be true before this event so this doesn't need to be set to true in the else block...
    // What this flag tracks is complicated because of the NavigationView sub items and the m_capturedPointers that are being tracked..
    // We do this check because PointerCaptureLost can sometimes take the place of PointerReleased events.
    // In these cases we need to test if the pointer is over the item to maintain the proper state.
    // In the case of touch input, we want to cancel anyway since there will be no pointer exited due to the pointer being cancelled.
    const bool isOutOfBounds = m_captureOwnerIsItem ?
        !IsPointerOverPresenter(args) :
        IsOutOfControlBounds(args.GetCurrentPoint(*this).Position());
    if (isOutOfBounds ||
        args.Pointer().PointerDeviceType() == winrt::PointerDeviceType::Touch)
    {
        m_isPointerOver = false;
    }

    m_capturedPointer = nullptr;
    m_captureOwner = nullptr;
    m_captureOwnerIsItem = false;
    ResetTrackedPointerId();
    UpdateVisualState(true);
}

bool NavigationViewItem::IsPointerOverPresenter(const winrt::PointerRoutedEventArgs& args)
{
    if (auto const presenter = GetPresenterOrItem().try_as<winrt::FrameworkElement>())
    {
        // Same conservative edge tolerance as IsOutOfControlBounds.
        const auto tolerance = 1.0;
        const auto point = args.GetCurrentPoint(presenter).Position();
        return point.X >= tolerance && point.X <= presenter.ActualWidth() - tolerance &&
            point.Y >= tolerance && point.Y <= presenter.ActualHeight() - tolerance;
    }
    return !IsOutOfControlBounds(args.GetCurrentPoint(*this).Position());
}

bool NavigationViewItem::IsOutOfControlBounds(const winrt::Point& point) {
    // This is a conservative check. It is okay to say we are
    // out of the bounds when close to the edge to account for rounding.
    const auto tolerance = 1.0;
    const auto actualWidth = ActualWidth();
    const auto actualHeight = ActualHeight();
    return point.X < tolerance ||
        point.X > actualWidth - tolerance ||
        point.Y < tolerance ||
        point.Y  > actualHeight - tolerance;
}

void NavigationViewItem::ProcessPointerOver(const winrt::PointerRoutedEventArgs& args)
{
    const bool ignorePointerId = IgnorePointerId(args);
    NAVIGATIONVIEW_TRACE_VERBOSE(*this, TRACE_MSG_METH_INT, METH_NAME, this, ignorePointerId);
    if (ignorePointerId)
    {
        return;
    }

    if (!m_isPointerOver)
    {
        m_isPointerOver = true;
        UpdateVisualState(true);
    }
}

void NavigationViewItem::HookInputEvents(const winrt::IControlProtected& controlProtected)
{
    winrt::UIElement const presenter = [this, controlProtected]()
    {
        if (auto presenter = GetTemplateChildT<winrt::NavigationViewItemPresenter>(c_navigationViewItemPresenterName, controlProtected))
        {
            m_navigationViewItemPresenter.set(presenter);
            return presenter.try_as<winrt::UIElement>();
        }
        // We don't have a presenter, so we are our own presenter.
        return this->try_as<winrt::UIElement>();
    }();

    MUX_ASSERT(presenter);

    // Handlers that set flags are skipped when args.Handled is already True.
    m_presenterPointerPressedRevoker = presenter.PointerPressed(winrt::auto_revoke, { this, &NavigationViewItem::OnPresenterPointerPressed });
    m_presenterPointerEnteredRevoker = presenter.PointerEntered(winrt::auto_revoke, { this, &NavigationViewItem::OnPresenterPointerEntered });
    m_presenterPointerMovedRevoker = presenter.PointerMoved(winrt::auto_revoke, { this, &NavigationViewItem::OnPresenterPointerMoved });

    // Handlers that reset flags are not skipped when args.Handled is already True to avoid broken states.
    m_presenterPointerReleasedRevoker = AddRoutedEventHandler<RoutedEventType::PointerReleased>(
        presenter,
        { this, &NavigationViewItem::OnPresenterPointerReleased },
        true /*handledEventsToo*/);
    m_presenterPointerExitedRevoker = AddRoutedEventHandler<RoutedEventType::PointerExited>(
        presenter,
        { this, &NavigationViewItem::OnPresenterPointerExited },
        true /*handledEventsToo*/);
    m_presenterPointerCanceledRevoker = AddRoutedEventHandler<RoutedEventType::PointerCanceled>(
        presenter,
        { this, &NavigationViewItem::OnPresenterPointerCanceled },
        true /*handledEventsToo*/);
    m_presenterPointerCaptureLostRevoker = AddRoutedEventHandler<RoutedEventType::PointerCaptureLost>(
        presenter,
        { this, &NavigationViewItem::OnPresenterPointerCaptureLost },
        true /*handledEventsToo*/);
}

void NavigationViewItem::UnhookInputEvents()
{
    m_isItemDragCandidate = false;
    if (m_captureOwnerIsItem)
    {
        m_isPressed = false;
        m_isPointerOver = false;
        ResetTrackedPointerId();
        ReleaseCapturedPointer();
    }
    m_presenterPointerPressedRevoker.revoke();
    m_presenterPointerEnteredRevoker.revoke();
    m_presenterPointerMovedRevoker.revoke();
    m_presenterPointerReleasedRevoker.revoke();
    m_presenterPointerExitedRevoker.revoke();
    m_presenterPointerCanceledRevoker.revoke();
    m_presenterPointerCaptureLostRevoker.revoke();
}

void NavigationViewItem::UnhookEventsAndClearFields()
{
    UnhookInputEvents();

    m_flyoutClosingRevoker.revoke();
    m_splitViewIsPaneOpenChangedRevoker.revoke();
    m_splitViewDisplayModeChangedRevoker.revoke();
    m_splitViewCompactPaneLengthChangedRevoker.revoke();
    m_repeaterElementPreparedRevoker.revoke();
    m_repeaterElementClearingRevoker.revoke();
    m_isEnabledChangedRevoker.revoke();
    m_itemsSourceViewCollectionChangedRevoker.revoke();

    m_rootGrid.set(nullptr);
    m_navigationViewItemPresenter.set(nullptr);
    m_toolTip.set(nullptr);
    m_repeater.set(nullptr);
    m_itemsSourceView.set(nullptr);
    m_flyoutContentGrid.set(nullptr);
}

void NavigationViewItem::PrepNavigationViewItem(const winrt::SplitView& splitView)
{
    // XAML's weak reference is cleared when reference tracking collects the item.
    const winrt::DependencyPropertyChangedCallback callback =
        [weakThis = winrt::weak_ref<winrt::NavigationViewItem>(*this)](
            const winrt::DependencyObject& sender, const winrt::DependencyProperty& property)
        {
            if (auto const item = weakThis.get())
            {
                winrt::get_self<NavigationViewItem>(item)->OnSplitViewPropertyChanged(sender, property);
            }
        };

    m_splitViewIsPaneOpenChangedRevoker = RegisterPropertyChanged(splitView,
        winrt::SplitView::IsPaneOpenProperty(), callback);
    m_splitViewDisplayModeChangedRevoker = RegisterPropertyChanged(splitView,
        winrt::SplitView::DisplayModeProperty(), callback);
    m_splitViewCompactPaneLengthChangedRevoker = RegisterPropertyChanged(splitView,
        winrt::SplitView::CompactPaneLengthProperty(), callback);

    UpdateCompactPaneLength();
    UpdateIsClosedCompact();
}
