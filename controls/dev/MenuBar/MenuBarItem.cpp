// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "MenuBar.h"
#include "MenuBarItem.h"
#include "MenuBarItemFlyout.h"
#include "Vector.h"
#include "VectorIterator.h"
#include "MenuBarItemAutomationPeer.h"

MenuBarItem::MenuBarItem()
{   
    SetDefaultStyleKey(this);

    auto items = winrt::make<Vector<winrt::MenuFlyoutItemBase>>();
    auto observableVector = items.try_as<winrt::IObservableVector<winrt::MenuFlyoutItemBase>>();
    observableVector.VectorChanged({ this, &MenuBarItem::OnItemsVectorChanged });
    SetValue(s_ItemsProperty, items);
}

MenuBarItem::~MenuBarItem()
{
    DetachEventHandlers(true);
}

// IUIElement / IUIElementOverridesHelper
winrt::AutomationPeer MenuBarItem::OnCreateAutomationPeer()
{
    return winrt::make<MenuBarItemAutomationPeer>(*this);
}

// IFramework Override
void MenuBarItem::OnApplyTemplate()
{
    m_button.set(GetTemplateChildT<winrt::Button>(L"ContentButton", *this));

    auto menuBar = SharedHelpers::GetAncestorOfType<winrt::MenuBar>(winrt::VisualTreeHelper::GetParent(*this));
    if (menuBar)
    {
        m_menuBar = winrt::make_weak(menuBar);
        // Ask parent MenuBar for its root to enable pass through
        winrt::get_self<MenuBar>(menuBar)->RequestPassThroughElement(*this);
    }

    PopulateContent();
    DetachEventHandlers();
    AttachEventHandlers();
}

void MenuBarItem::PopulateContent()
{
    // Create flyout
    winrt::MenuBarItemFlyout flyout;

    for (winrt::MenuFlyoutItemBase const& flyoutItem : Items())
    {
        flyout.Items().Append(flyoutItem);
    }

    flyout.Placement(winrt::FlyoutPlacementMode::Bottom);

    if (m_passThroughElement)
    {
        if (winrt::IFlyoutBase flyoutBase = flyout)
        {
            flyout.OverlayInputPassThroughElement(m_passThroughElement.get());
        }
    }
    m_flyout.set(flyout);

    if (auto button = m_button.get())
    {
        button.IsAccessKeyScope(true);
        button.ContextFlyout(flyout);
    }
}

void MenuBarItem::AttachEventHandlers()
{
    if (auto button = m_button.get())
    {
        m_pressedRevoker = RegisterPropertyChanged(button, winrt::ButtonBase::IsPressedProperty(), { this, &MenuBarItem::OnVisualPropertyChanged });
        m_pointerOverRevoker = RegisterPropertyChanged(button, winrt::ButtonBase::IsPointerOverProperty(), { this, &MenuBarItem::OnVisualPropertyChanged });
    }

    m_onMenuBarItemPointerPressedRevoker = AddRoutedEventHandler<RoutedEventType::PointerPressed>(
        *this,
        [this](auto const& sender, auto const& args)
        {
            OnMenuBarItemPointerPressed(sender, args);
        },
        true /*handledEventsToo*/
    );

    m_onMenuBarItemKeyDownRevoker = AddRoutedEventHandler<RoutedEventType::KeyDown>(
        *this,
        [this](auto const& sender, auto const& args)
        {
            OnMenuBarItemKeyDown(sender, args);
        },
        true /*handledEventsToo*/
    );

    if (auto flyout = m_flyout.get())
    {
        m_flyoutClosedRevoker = flyout.Closed(winrt::auto_revoke, { this, &MenuBarItem::OnFlyoutClosed });
        m_flyoutOpeningRevoker = flyout.Opening(winrt::auto_revoke, { this, &MenuBarItem::OnFlyoutOpening });
        m_flyoutOpenedRevoker = flyout.Opened(winrt::auto_revoke, { this, &MenuBarItem::OnFlyoutOpened });
    }

    m_pointerEnteredRevoker = PointerEntered(winrt::auto_revoke, { this, &MenuBarItem::OnMenuBarItemPointerEntered });

    m_accessKeyInvokedRevoker = AccessKeyInvoked(winrt::auto_revoke, { this, &MenuBarItem::OnMenuBarItemAccessKeyInvoked });
}

void MenuBarItem::DetachEventHandlers(bool useSafeGet)
{
    m_pressedRevoker.revoke();
    m_pointerOverRevoker.revoke();

    m_presenterKeyDownRevoker.revoke();
    m_subPresenterKeyDownRevokers.clear();
    m_gettingFocusRevoker.revoke();

    m_flyoutClosedRevoker.revoke();
    m_flyoutOpeningRevoker.revoke();
    m_flyoutOpenedRevoker.revoke();

    m_onMenuBarItemPointerPressedRevoker.revoke();
    m_onMenuBarItemKeyDownRevoker.revoke();
}

// Event Handlers
void MenuBarItem::OnMenuBarItemPointerEntered(winrt::IInspectable const& sender, winrt::PointerRoutedEventArgs const& args)
{
    if (auto menuBar = m_menuBar.get())
    {
        const auto flyoutOpen = (winrt::get_self<MenuBar>(menuBar)->IsFlyoutOpen());
        if (flyoutOpen)
        {
            ShowMenuFlyout();
        }
    }
}

void MenuBarItem::OnMenuBarItemPointerPressed(winrt::IInspectable const& sender, winrt::PointerRoutedEventArgs const& args)
{
    if (auto menuBar = m_menuBar.get())
    {
        const auto flyoutOpen = (winrt::get_self<MenuBar>(menuBar)->IsFlyoutOpen());
        if (!flyoutOpen)
        {
            ShowMenuFlyout();
        }
    }
}

void MenuBarItem::OnMenuBarItemKeyDown( winrt::IInspectable const& sender, winrt::KeyRoutedEventArgs const& args)
{
    const auto isAltDown = (winrt::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::VirtualKey::Menu) & winrt::CoreVirtualKeyStates::Down) == winrt::CoreVirtualKeyStates::Down;

    if(!isAltDown)
    {
        const auto key = args.Key();
        if (key == winrt::VirtualKey::Down
            || key == winrt::VirtualKey::Enter
            || key == winrt::VirtualKey::Space)
        {
            ShowMenuFlyout();
        }
        else if (key == winrt::VirtualKey::Right)
        {
            if (FlowDirection() == winrt::FlowDirection::RightToLeft)
            {
                MoveFocusTo(FlyoutLocation::Left);
            }
            else
            {
                MoveFocusTo(FlyoutLocation::Right);
            }
            args.Handled(TRUE);
        }
        else if (key == winrt::VirtualKey::Left)
        {
            if (FlowDirection() == winrt::FlowDirection::RightToLeft)
            {
                MoveFocusTo(FlyoutLocation::Right);
            }
            else
            {
                MoveFocusTo(FlyoutLocation::Left);
            }
            args.Handled(TRUE);
        }
    }
}

void MenuBarItem::OnPresenterKeyDown( winrt::IInspectable const& sender, winrt::KeyRoutedEventArgs const& args)
{
    const auto isAltDown = (winrt::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::VirtualKey::Menu) & winrt::CoreVirtualKeyStates::Down) == winrt::CoreVirtualKeyStates::Down;
    if (isAltDown)
    {
        return;
    }

    const auto key = args.Key();
    if (key == winrt::VirtualKey::Right)
    {
        if (FlowDirection() == winrt::FlowDirection::RightToLeft)
        {
            OpenFlyoutFrom(FlyoutLocation::Left);
        }
        else
        {
            OpenFlyoutFrom(FlyoutLocation::Right);
        }
        args.Handled(true);
    }
    else if (key == winrt::VirtualKey::Left)
    {
        if (FlowDirection() == winrt::FlowDirection::RightToLeft)
        {
            OpenFlyoutFrom(FlyoutLocation::Right);
        }
        else
        {
            OpenFlyoutFrom(FlyoutLocation::Left);
        }
        args.Handled(true);
    }
}

void MenuBarItem::OnGettingFocus(winrt::IInspectable const& /*sender*/, winrt::GettingFocusEventArgs const& args)
{
    if (!m_isFlyoutOpen)
    {
        return;
    }

    const auto newFocusedElement = args.NewFocusedElement();
    if (!newFocusedElement)
    {
        return;
    }

    const auto presenter = SharedHelpers::GetAncestorOfType<winrt::MenuFlyoutPresenter>(newFocusedElement);
    const auto flyout = m_flyout.safe_get();
    const auto topLevelPresenter = flyout ? winrt::get_self<MenuBarItemFlyout>(flyout)->m_presenter.safe_get() : nullptr;
    if (!presenter || presenter == topLevelPresenter)
    {
        return;
    }

    // Handlers stay attached until the flyout closes: a focus move out of a submenu can still be canceled, and a submenu
    // reuses its presenter when it opens again.
    const bool alreadyTracked = std::any_of(
        m_subPresenterKeyDownRevokers.begin(),
        m_subPresenterKeyDownRevokers.end(),
        [&presenter](auto const& entry)
        {
            return entry.first.get() == presenter;
        });
    if (alreadyTracked)
    {
        return;
    }

    if (IsSubPresenterOfFlyout(presenter))
    {
        auto const weakThis = winrt::make_weak(static_cast<winrt::MenuBarItem>(*this));
        m_subPresenterKeyDownRevokers.emplace_back(
            winrt::make_weak(presenter),
            presenter.KeyDown(
                winrt::auto_revoke,
                [weakThis](auto const& sender, auto const& keyArgs)
                {
                    // Key() also reports the gamepad's D-pad and thumbstick as arrow keys. They keep moving focus inside a submenu.
                    if (keyArgs.Key() != keyArgs.OriginalKey())
                    {
                        return;
                    }
                    if (auto const strongThis = weakThis.get())
                    {
                        winrt::get_self<MenuBarItem>(strongThis)->OnPresenterKeyDown(sender, keyArgs);
                    }
                }));
    }
}

bool MenuBarItem::IsSubPresenterOfFlyout(winrt::MenuFlyoutPresenter const& presenter)
{
    const auto targetItemsSource = presenter.ItemsSource();
    const auto flyout = m_flyout.safe_get();
    if (!targetItemsSource || !flyout)
    {
        return false;
    }

    std::vector<winrt::IVector<winrt::MenuFlyoutItemBase>> pendingLists;
    pendingLists.push_back(flyout.Items());

    while (!pendingLists.empty())
    {
        auto currentList = std::move(pendingLists.back());
        pendingLists.pop_back();

        for (const auto& item : currentList)
        {
            winrt::IVector<winrt::MenuFlyoutItemBase> subItems{ nullptr };
            if (const auto subItem = item.try_as<winrt::MenuFlyoutSubItem>())
            {
                subItems = subItem.Items();
            }
            else if (const auto splitItem = item.try_as<winrt::SplitMenuFlyoutItem>())
            {
                subItems = splitItem.Items();
            }

            if (subItems)
            {
                if (subItems == targetItemsSource)
                {
                    return true;
                }
                if (subItems.Size() > 0)
                {
                    pendingLists.push_back(std::move(subItems));
                }
            }
        }
    }

    return false;
}

void MenuBarItem::OnItemsVectorChanged(winrt::Collections::IObservableVector<winrt::MenuFlyoutItemBase> const& sender, winrt::Collections::IVectorChangedEventArgs const& e)
{
    if (auto flyout = m_flyout.safe_get())
    {
        const auto index = e.Index();
        switch (e.CollectionChange())
        {
        case winrt::Collections::CollectionChange::ItemInserted:
            flyout.Items().InsertAt(index, Items().GetAt(index));
            break;
        case winrt::Collections::CollectionChange::ItemRemoved:
            flyout.Items().RemoveAt(index);
            break;
        case winrt::Collections::CollectionChange::ItemChanged:
            flyout.Items().SetAt(index, Items().GetAt(index));
            break;
        case winrt::Collections::CollectionChange::Reset:
            flyout.Items().Clear();
            for (const auto& item : Items())
            {
                flyout.Items().Append(item);
            }
            break;
        default:
            break;
        }
    }
}

void MenuBarItem::OnMenuBarItemAccessKeyInvoked(winrt::IInspectable const& sender, winrt::AccessKeyInvokedEventArgs const& args)
{
    ShowMenuFlyout();
    args.Handled(true);
}

// Menu Flyout actions
void MenuBarItem::ShowMenuFlyout()
{
    if (Items().Size() != 0)
    {
        if (auto button = m_button.get())
        {
            const auto width = static_cast<float>(button.ActualWidth());
            const auto height = static_cast<float>(button.ActualHeight());

            // Sets an exclusion rect over the button that generates the flyout so that even if the menu opens upwards
            // (which is the default in touch mode) it doesn't cover the menu bar button.
            winrt::FlyoutShowOptions options{};
            options.Position(winrt::Point(0, height));
            options.Placement(winrt::FlyoutPlacementMode::Bottom);
            options.ExclusionRect(winrt::Rect(0, 0, width, height));
            m_flyout.get().ShowAt(button, options);
        }
    }
}

void MenuBarItem::CloseMenuFlyout()
{
    m_flyout.get().Hide();
}

void MenuBarItem::OpenFlyoutFrom(FlyoutLocation location)
{
    if (auto menuBar = m_menuBar.get())
    {
        uint32_t index = 0;
        menuBar.Items().IndexOf(*this, index);
        CloseMenuFlyout();
        if (location == FlyoutLocation::Left)
        {
            if (const auto item = TryGetImplementation<MenuBarItem>(FocusAndReturnNextFocusableItem(index, -1)))
            {
                item->ShowMenuFlyout();
            }
        }
        else
        {
            if (const auto item = TryGetImplementation<MenuBarItem>(FocusAndReturnNextFocusableItem(index, +1)))
            {
                item->ShowMenuFlyout();
            }
        }
    }
}


winrt::MenuBarItem MenuBarItem::FocusAndReturnNextFocusableItem(int index, int direction)
{
    if (const auto menuBar = m_menuBar.get())
    {
        const int itemsCount = menuBar.Items().Size();
        // index + direction might be negative so account for that by adding itemsCount.
        int itemIndex = (index + direction + itemsCount) % itemsCount;
        while (!menuBar.Items().GetAt(itemIndex).Focus(winrt::FocusState::Programmatic))
        {
            // index + direction might be negative so account for that by adding itemsCount.
            itemIndex = (itemIndex + direction + itemsCount) % itemsCount;
            if (itemIndex == index)
            {
                // We are where we started, return no new item.
                return nullptr;
            }
        }
        return menuBar.Items().GetAt(itemIndex);
    }
    return nullptr;
}

void MenuBarItem::MoveFocusTo(FlyoutLocation location)
{
    if (auto menuBar = m_menuBar.get())
    {
        uint32_t index = 0;
        menuBar.Items().IndexOf(*this, index);
        if (location == FlyoutLocation::Left)
        {
            winrt::get_self<MenuBarItem>(menuBar.Items().GetAt(((index - 1) + menuBar.Items().Size()) % menuBar.Items().Size()))->Focus(winrt::FocusState::Programmatic);
        }
        else
        {
            winrt::get_self<MenuBarItem>(menuBar.Items().GetAt((index + 1) % menuBar.Items().Size()))->Focus(winrt::FocusState::Programmatic);
        }
    }
}

void MenuBarItem::AddPassThroughElement(const winrt::DependencyObject& element)
{
    m_passThroughElement = winrt::make_weak(element);
}

bool MenuBarItem::IsFlyoutOpen()
{
    return m_isFlyoutOpen;
}

void MenuBarItem::Invoke()
{
    if (IsFlyoutOpen())
    {
        CloseMenuFlyout();
    }
    else
    {
        ShowMenuFlyout();
    }
}

// Menu Flyout Events
void MenuBarItem::OnFlyoutClosed( winrt::IInspectable const& sender, winrt::IInspectable const& args)
{
    // The check in OnFlyoutOpening can get here before Closed does.
    if (!std::exchange(m_isFlyoutOpen, false))
    {
        return;
    }

    m_presenterKeyDownRevoker.revoke();
    m_subPresenterKeyDownRevokers.clear();
    m_gettingFocusRevoker.revoke();

    if (auto menuBar = m_menuBar.get())
    {
        winrt::get_self<MenuBar>(menuBar)->IsFlyoutOpen(*this, false);
    }

    UpdateVisualStates();

    if (winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::PropertyChanged))
    {
        SharedHelpers::RaiseAutomationPropertyChangedEvent(*this, winrt::ExpandCollapseState::Expanded, winrt::ExpandCollapseState::Collapsed);
    }
}

void MenuBarItem::OnFlyoutOpening( winrt::IInspectable const& sender, winrt::IInspectable const& args)
{
    Focus(winrt::FocusState::Programmatic);

    const bool wasFlyoutOpen = std::exchange(m_isFlyoutOpen, true);
    const uint64_t openingVersion = ++m_flyoutOpeningVersion;

    m_subPresenterKeyDownRevokers.clear();
    m_gettingFocusRevoker.revoke();
    if (const auto flyout = m_flyout.safe_get())
    {
        if (const auto presenter = winrt::get_self<MenuBarItemFlyout>(flyout)->m_presenter.safe_get())
        {
            m_presenterKeyDownRevoker = presenter.KeyDown(winrt::auto_revoke, { this, &MenuBarItem::OnPresenterKeyDown });
        }
    }

    if (auto menuBar = m_menuBar.get())
    {
        winrt::get_self<MenuBar>(menuBar)->IsFlyoutOpen(*this, true);
    }

    UpdateVisualStates();

    // Not in OnFlyoutOpened: by then focus, and a screen reader with it, has moved into the menu.
    if (!wasFlyoutOpen && winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::PropertyChanged))
    {
        SharedHelpers::RaiseAutomationPropertyChangedEvent(*this, winrt::ExpandCollapseState::Collapsed, winrt::ExpandCollapseState::Expanded);
    }

    // The opening can still be canceled, for example with Hide(), and then Closed never comes. So look again afterwards.
    DispatcherQueue().TryEnqueue(winrt::DispatcherQueueHandler(
        [weakThis = winrt::make_weak(static_cast<winrt::MenuBarItem>(*this)),
         weakFlyout = winrt::make_weak(sender.as<winrt::FlyoutBase>()),
         openingVersion]()
        {
            if (auto const strongThis = weakThis.get())
            {
                auto const menuBarItem = winrt::get_self<MenuBarItem>(strongThis);
                auto const flyout = weakFlyout.get();
                if (menuBarItem->m_flyoutOpeningVersion == openingVersion &&
                    !(flyout && flyout.IsOpen()))
                {
                    menuBarItem->OnFlyoutClosed(nullptr, nullptr);
                }
            }
        }));
}

void MenuBarItem::OnFlyoutOpened(winrt::IInspectable const& /*sender*/, winrt::IInspectable const& /*args*/)
{
    if (!m_isFlyoutOpen)
    {
        return;
    }

    // Subscribe to the static FocusManager::GettingFocus event only after the flyout actually opens
    // (skipping canceled Opening calls that never raise Closed) and retain a projected weak owner so
    // an earlier handler releasing a detached MenuBarItem cannot invoke a destroyed callback.
    auto const weakThis = winrt::make_weak(static_cast<winrt::MenuBarItem>(*this));
    m_gettingFocusRevoker = winrt::FocusManager::GettingFocus(
        winrt::auto_revoke,
        [weakThis](auto const& sender, auto const& args)
        {
            if (auto const strongThis = weakThis.get())
            {
                winrt::get_self<MenuBarItem>(strongThis)->OnGettingFocus(sender, args);
            }
        });
}

void MenuBarItem::OnVisualPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    UpdateVisualStates();
}

void MenuBarItem::UpdateVisualStates()
{
    if (auto button = m_button.get())
    {
        if (button.IsPressed())
        {
            winrt::VisualStateManager::GoToState(*this, L"Pressed", false);
        }
        else if (button.IsPointerOver())
        {
            winrt::VisualStateManager::GoToState(*this, L"PointerOver", false);
        }
        else
        {
            if (m_isFlyoutOpen)
            {
                winrt::VisualStateManager::GoToState(*this, L"Selected", false);
            }
            else
            {
                winrt::VisualStateManager::GoToState(*this, L"Normal", false);
            }
        }
    }
}
