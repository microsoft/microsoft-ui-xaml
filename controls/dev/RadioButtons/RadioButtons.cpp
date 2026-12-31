// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "RadioButtons.h"
#include "RadioButtonsAutomationPeer.h"
#include "Vector.h"
#include "RuntimeProfiler.h"
#include "ResourceAccessor.h"
#ifdef DBG
#include "RadioButtonsTestHooks.h"
#endif

RadioButtons::RadioButtons()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_RadioButtons);

    auto const items = winrt::make<Vector<winrt::IInspectable>>();
    SetValue(s_ItemsProperty, items);

    SetDefaultStyleKey(this);

    // Override normal up/down/left/right behavior -- down should always go to the next item and up to the previous.
    // left and right should be spacial but contained to the RadioButtons control. We have to attach to PreviewKeyDown
    // because RadioButton has a key down handler for up and down that gets called before we can intercept. Issue #1634.
    PreviewKeyDown({ this, &RadioButtons::OnChildPreviewKeyDown });

    AccessKeyInvoked({ this, &RadioButtons::OnAccessKeyInvoked });
    GettingFocus({ this, &RadioButtons::OnGettingFocus });

    m_radioButtonsElementFactory = winrt::make_self<RadioButtonsElementFactory>();

    // RadioButtons adds handlers to its child radio button elements' checked and unchecked events.
    // To ensure proper lifetime management we create revokers for these elements and attach
    // the revokers to the child radio button via this attached property.  This way, if/when the child
    // is cleaned up we will automatically revoke the handler.
    s_childHandlersProperty =
        InitializeDependencyProperty(
            s_childHandlersPropertyName,
            winrt::name_of<ChildHandlers>(),
            winrt::name_of<winrt::RadioButtons>(),
            true /* isAttached */,
            nullptr,
            nullptr);
}

winrt::AutomationPeer RadioButtons::OnCreateAutomationPeer()
{
    return winrt::make<RadioButtonsAutomationPeer>(*this);
}


void RadioButtons::OnApplyTemplate()
{
    const winrt::IControlProtected controlProtected{ *this };

    m_isEnabledChangedRevoker = IsEnabledChanged(winrt::auto_revoke, { this,  &RadioButtons::OnIsEnabledChanged });

    m_repeater.set([this, controlProtected]() {
        if (auto const repeater = GetTemplateChildT<winrt::ItemsRepeater>(s_repeaterName, controlProtected))
        {
            repeater.ItemTemplate(*m_radioButtonsElementFactory);

            m_repeaterElementPreparedRevoker = repeater.ElementPrepared(winrt::auto_revoke, { this, &RadioButtons::OnRepeaterElementPrepared });
            m_repeaterElementClearingRevoker = repeater.ElementClearing(winrt::auto_revoke, { this, &RadioButtons::OnRepeaterElementClearing });
            m_repeaterElementIndexChangedRevoker = repeater.ElementIndexChanged(winrt::auto_revoke, { this, &RadioButtons::OnRepeaterElementIndexChanged });
            m_repeaterLoadedRevoker = repeater.Loaded(winrt::auto_revoke, { this, &RadioButtons::OnRepeaterLoaded });
            return repeater;
        }
        return static_cast<winrt::ItemsRepeater>(nullptr);
    }());

    UpdateItemsSource();
    UpdateVisualStateForIsEnabledChange();
}

static bool IsRealizedItemContainer(const winrt::ItemsRepeater& repeater, const winrt::DependencyObject& element)
{
    auto const elementAsUIE = element.try_as<winrt::UIElement>();
    return elementAsUIE && repeater.GetElementIndex(elementAsUIE) >= 0;
}

// When focus comes from outside the RadioButtons control we will put focus on the selected radio button.
void RadioButtons::OnGettingFocus(const winrt::IInspectable&, const winrt::GettingFocusEventArgs& args)
{
    if (auto const repeater = m_repeater.get())
    {
        auto const inputDevice = args.InputDevice();
        if (inputDevice == winrt::FocusInputDeviceKind::Keyboard)
        {
            // If focus is coming from outside the repeater, put focus on the selected item.
            auto const oldFocusedElement = args.OldFocusedElement();
            if (!oldFocusedElement || repeater != winrt::VisualTreeHelper::GetParent(oldFocusedElement))
            {
                if (auto const selectedItem = repeater.TryGetElement(m_selectedIndex))
                {
                    if (args.TrySetNewFocusedElement(selectedItem))
                    {
                        args.Handled(true);
                    }
                }
            }

            // Selection follows focus unless control is held down, or focus is only leaving a container that was
            // recycled because its item was removed or replaced.
            else if ((winrt::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::VirtualKey::Control) & winrt::CoreVirtualKeyStates::Down) != winrt::CoreVirtualKeyStates::Down &&
                IsRealizedItemContainer(repeater, oldFocusedElement))
            {
                if (auto const newFocusedElementAsUIE = args.NewFocusedElement().as<winrt::UIElement>())
                {
                    Select(repeater.GetElementIndex(newFocusedElementAsUIE));
                    args.Handled(true);
                }
            }
        }
    }
}

void RadioButtons::OnRepeaterLoaded(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    if (auto const repeater = m_repeater.get())
    {
        if (m_testHooksEnabled)
        {
            AttachToLayoutChanged();
        }

        m_blockSelecting = false;
        if (SelectedIndex() == -1 && SelectedItem())
        {
            UpdateSelectedItem();
        }
        else
        {
            UpdateSelectedIndex();
        }

        OnRepeaterCollectionChanged(nullptr, nullptr);
    }
}

void RadioButtons::OnChildPreviewKeyDown(const winrt::IInspectable&, const winrt::KeyRoutedEventArgs& args)
{
    switch (args.Key())
    {
    case winrt::VirtualKey::Down:
        if (MoveFocusNext())
        {
            return args.Handled(true);
        }
        else if (args.OriginalKey() == winrt::VirtualKey::GamepadDPadDown)
        {
            if (winrt::FocusManager::TryMoveFocus(winrt::FocusNavigationDirection::Next, GetFindNextElementOptions(false /*useThisAsSearchRoot*/)))
            {
                return args.Handled(true);
            }
        }
        args.Handled(HandleEdgeCaseFocus(false, args.OriginalSource()));
        break;
    case winrt::VirtualKey::Up:
        if (MoveFocusPrevious())
        {
            return args.Handled(true);
        }
        else if (args.OriginalKey() == winrt::VirtualKey::GamepadDPadUp)
        {
            if (winrt::FocusManager::TryMoveFocus(winrt::FocusNavigationDirection::Previous, GetFindNextElementOptions(false /*useThisAsSearchRoot*/)))
            {
                return args.Handled(true);
            }
        }
        args.Handled(HandleEdgeCaseFocus(true, args.OriginalSource()));
        break;
    case winrt::VirtualKey::Right:
        if (winrt::FocusManager::TryMoveFocus(winrt::FocusNavigationDirection::Right,
                GetFindNextElementOptions(args.OriginalKey() != winrt::VirtualKey::GamepadDPadRight /*useThisAsSearchRoot*/)))
        {
            return args.Handled(true);
        }
        args.Handled(HandleEdgeCaseFocus(false, args.OriginalSource()));
        break;

    case winrt::VirtualKey::Left:
        if (winrt::FocusManager::TryMoveFocus(winrt::FocusNavigationDirection::Left,
            GetFindNextElementOptions(args.OriginalKey() != winrt::VirtualKey::GamepadDPadLeft /*useThisAsSearchRoot*/)))
        {
            return args.Handled(true);
        }
        args.Handled(HandleEdgeCaseFocus(true, args.OriginalSource()));
        break;

    default:
        break;
    }
}

void RadioButtons::OnAccessKeyInvoked(const winrt::UIElement&, const winrt::AccessKeyInvokedEventArgs& args)
{
    // If RadioButtons is an AccessKeyScope then we do not want to handle the access
    // key invoked event because the user has (probably) set up access keys for the
    // RadioButton elements.
    if (!IsAccessKeyScope())
    {
        if (m_selectedIndex)
        {
            if (auto const repeater = m_repeater.get())
            {
                if (auto const selectedItem = repeater.TryGetElement(m_selectedIndex))
                {
                    if (auto const selectedItemAsControl = selectedItem.try_as<winrt::Control>())
                    {
                        return args.Handled(selectedItemAsControl.Focus(winrt::FocusState::Programmatic));
                    }
                }
            }
        }
        // If we don't have a selected index, focus the RadioButton's which under normal
        // circumstances will put focus on the first radio button.
        args.Handled(this->Focus(winrt::FocusState::Programmatic));
    }
}

// If we haven't handled the key yet and the original source was the first(for up and left)
// or last(for down and right) element in the repeater we need to handle the key so
// RadioButton doesn't, which would result in the behavior.
bool RadioButtons::HandleEdgeCaseFocus(bool first, const winrt::IInspectable& source)
{
    if (auto const repeater = m_repeater.get())
    {
        if (auto const sourceAsUIElement = source.try_as<winrt::UIElement>())
        {
            auto const index = [first, repeater]()
            {
                if (first)
                {
                    return 0;
                }
                if (auto const itemsSourceView = repeater.ItemsSourceView())
                {
                    return itemsSourceView.Count() - 1;
                }
                return -1;
            }();

            if (repeater.GetElementIndex(sourceAsUIElement) == index)
            {
                return true;
            }
        }
    }
    return false;
}

winrt::FindNextElementOptions RadioButtons::GetFindNextElementOptions(bool useThisAsSearchRoot)
{
    auto const findNextElementOptions = winrt::FindNextElementOptions{};
    findNextElementOptions.SearchRoot(useThisAsSearchRoot ? *this : this->XamlRoot().Content());
    return findNextElementOptions;
}

void RadioButtons::OnRepeaterElementPrepared(const winrt::ItemsRepeater&, const winrt::ItemsRepeaterElementPreparedEventArgs& args)
{
    if (auto const element = args.Element())
    {
        if (auto const toggleButton = element.try_as<winrt::ToggleButton>())
        {
            auto childHandlers = winrt::make_self<ChildHandlers>();
            childHandlers->checkedRevoker = toggleButton.Checked(winrt::auto_revoke, { this, &RadioButtons::OnChildChecked });
            childHandlers->uncheckedRevoker = toggleButton.Unchecked(winrt::auto_revoke, { this, &RadioButtons::OnChildUnchecked });
                
            toggleButton.SetValue(s_childHandlersProperty, childHandlers.as<winrt::IInspectable>());

            // If the developer adds a checked toggle button to the collection, update selection to this item.
            if (SharedHelpers::IsTrue(toggleButton.IsChecked()))
            {
                Select(args.Index());
            }
            // Check the container of the selected item. Select could not check it when the item was selected before
            // its container was created, for example right after the item replaced another one.
            else if (args.Index() == m_selectedIndex && IsSelectedItemAt(args.Index()))
            {
                toggleButton.IsChecked(true);
            }
        }
        if (auto const repeater = m_repeater.get())
        {
            if (auto const itemSourceView = repeater.ItemsSourceView())
            {
                element.SetValue(winrt::AutomationProperties::PositionInSetProperty(), box_value(args.Index() + 1));
                element.SetValue(winrt::AutomationProperties::SizeOfSetProperty(), box_value(itemSourceView.Count()));
            }
        }
    }
}

void RadioButtons::OnRepeaterElementClearing(const winrt::ItemsRepeater&, const winrt::ItemsRepeaterElementClearingEventArgs& args)
{
    if (auto const element = args.Element())
    {
        element.SetValue(s_childHandlersProperty, nullptr);

        // If the removed element was the selected one, update selection to -1
        if (auto const elementAsToggle = element.try_as<winrt::ToggleButton>())
        {
            if (SharedHelpers::IsTrue(elementAsToggle.IsChecked()))
            {
                if (m_currentlySelecting)
                {
                    // Select clears the selection once it finishes. Uncheck the container now: a container from
                    // the ItemTemplate is recycled as is and would select its next item when it is reused.
                    elementAsToggle.IsChecked(false);
                    m_selectedContainerClearedWhileSelecting = true;
                }
                else
                {
                    Select(-1);
                }
            }
        }
    }
}

void RadioButtons::OnRepeaterElementIndexChanged(const winrt::ItemsRepeater&, const winrt::ItemsRepeaterElementIndexChangedEventArgs& args)
{
    if (auto const element = args.Element())
    {
        element.SetValue(winrt::AutomationProperties::PositionInSetProperty(), box_value(args.NewIndex() + 1));

        // When the selected item's index changes, update selection to match
        if (auto const elementAsToggle = element.try_as<winrt::ToggleButton>())
        {
            if (SharedHelpers::IsTrue(elementAsToggle.IsChecked()))
            {
                Select(args.NewIndex(), args.OldIndex() == m_selectedIndex /* selectedItemMoved */);
            }
        }
    }
}

void RadioButtons::OnRepeaterCollectionChanged(const winrt::IInspectable&, const winrt::IInspectable&)
{
    if (auto const repeater = m_repeater.get())
    {
        if (auto const itemSourceView = repeater.ItemsSourceView())
        {
            auto const count = itemSourceView.Count();
            for (auto index = 0; index < count; index++)
            {
                if (auto const element = repeater.TryGetElement(index))
                {
                    element.SetValue(winrt::AutomationProperties::SizeOfSetProperty(), box_value(count));
                }
            }
        }
    }
}

void RadioButtons::Select(int index, bool selectedItemMoved)
{
    bool selectedContainerCleared = false;
    int indexToSelectAfterwards = -1;
    if(!m_blockSelecting && !m_currentlySelecting && m_selectedIndex != index)
    {
        // Calling Select updates the checked state on the radio button being selected
        // and the radio button being unselected, as well as updates the SelectedIndex
        // and SelectedItem DP. All of these things would cause Select to be called so
        // we'll prevent reentrency with this m_currentlySelecting boolean.
        auto clearSelecting = gsl::finally([this]()
            {
                m_currentlySelecting = false;
                m_raisingSelectionChanged = false;
                m_selectedContainerClearedWhileSelecting = false;
                m_selectionSetBySelectionChangedHandler = SelectionSetBySelectionChangedHandler::None;
            });
        m_currentlySelecting = true;

        auto const previousSelectedIndex = m_selectedIndex;
        m_selectedIndex = index;

        auto const newSelectedItem = GetDataAtIndex(m_selectedIndex, true);
        // Uncheck the container at the previous index.
        GetDataAtIndex(previousSelectedIndex, false);
        // Report the item that was selected, not the one now at its index: the selected item may have been
        // removed or replaced by the collection change that triggered this selection change.
        auto const previousSelectedItem = m_selectedItem.get();
        m_selectedItem.set(newSelectedItem);
        // A null item at a valid index is still a selected item.
        m_hasSelectedItem = IsIndexInItemsRange(m_selectedIndex);

        SelectedIndex(m_selectedIndex);
        SelectedItem(newSelectedItem);

        // Emit an empty collection instead of one containing null. GetDataAtIndex
        // returns null when there is no selection (index == -1) or the index is out
        // of range, so a null item means there is nothing to report.
        auto const removedItems = winrt::single_threaded_vector<winrt::IInspectable>();
        if (previousSelectedItem)
        {
            removedItems.Append(previousSelectedItem);
        }
        auto const addedItems = winrt::single_threaded_vector<winrt::IInspectable>();
        if (newSelectedItem)
        {
            addedItems.Append(newSelectedItem);
        }

        // When the selected item only moved to another index (items were inserted or removed before it), the
        // selection did not change: like Selector, update SelectedIndex without raising SelectionChanged.
        if (!selectedItemMoved)
        {
            m_raisingSelectionChanged = true;
            m_selectionChangedEventSource(*this, winrt::SelectionChangedEventArgs(removedItems, addedItems));
            m_raisingSelectionChanged = false;
        }

        // A SelectionChanged handler removed or replaced the selected item, which recycled its container.
        if (m_selectedContainerClearedWhileSelecting)
        {
            selectedContainerCleared = true;
            indexToSelectAfterwards = GetIndexSetBySelectionChangedHandler();
        }
    }

    if (selectedContainerCleared)
    {
        // Select the item that the handler selected, if any (SelectedIndex and SelectedItem are not applied while
        // selecting), otherwise clear the selection. When the handler selected the item now at the selected index,
        // reset the index without raising SelectionChanged: Select then raises a single SelectionChanged for it, and
        // no handler can change the items between computing that index and selecting it.
        if (indexToSelectAfterwards == m_selectedIndex)
        {
            m_selectedIndex = -1;
        }
        Select(indexToSelectAfterwards);
    }
}

int RadioButtons::GetIndexSetBySelectionChangedHandler()
{
    switch (m_selectionSetBySelectionChangedHandler)
    {
    case SelectionSetBySelectionChangedHandler::Index:
        return SelectedIndex();
    case SelectionSetBySelectionChangedHandler::Item:
        if (auto const repeater = m_repeater.get())
        {
            if (auto const itemsSourceView = repeater.ItemsSourceView())
            {
                return itemsSourceView.IndexOf(SelectedItem());
            }
        }
        return -1;
    default:
        return -1;
    }
}

// Whether the item at index is the item selected by the last Select call. m_selectedIndex is not updated when the
// collection changes while Select raises SelectionChanged, so it can point to another item.
bool RadioButtons::IsSelectedItemAt(int index)
{
    if (m_hasSelectedItem)
    {
        if (auto const repeater = m_repeater.get())
        {
            if (auto const itemsSourceView = repeater.ItemsSourceView())
            {
                if (index >= 0 && index < itemsSourceView.Count())
                {
                    auto const item = itemsSourceView.GetAt(index);
                    auto const selectedItem = m_selectedItem.get();
                    if (!selectedItem)
                    {
                        // The selected item is a null item.
                        return !item;
                    }
                    // A source of value-type items can return a new boxed value on each read, so compare
                    // with the source's equality when the references differ.
                    return item == selectedItem ||
                        itemsSourceView.IndexOf(selectedItem) == index;
                }
            }
        }
    }
    return false;
}

bool RadioButtons::IsIndexInItemsRange(int index)
{
    if (auto const repeater = m_repeater.get())
    {
        if (auto const itemsSourceView = repeater.ItemsSourceView())
        {
            return index >= 0 && index < itemsSourceView.Count();
        }
    }
    return false;
}

winrt::IInspectable RadioButtons::GetDataAtIndex(int index, bool containerIsChecked)
{
    if (auto const repeater = m_repeater.get())
    {
        if (auto const item = repeater.TryGetElement(index))
        {
            if (auto const itemAsToggleButton = item.try_as<winrt::ToggleButton>())
            {
                itemAsToggleButton.IsChecked(containerIsChecked);
            }
        }
        if (index >= 0)
        {
            if (auto const itemsSourceView = repeater.ItemsSourceView())
            {
                if (index < itemsSourceView.Count())
                {
                    return itemsSourceView.GetAt(index);
                }
            }
        }
    }
    return static_cast<winrt::IInspectable>(nullptr);
}

void RadioButtons::OnChildChecked(const winrt::IInspectable& sender, const winrt::RoutedEventArgs&)
{
    if (!m_currentlySelecting)
    {
        if (auto const repeater = m_repeater.get())
        {
            if (auto const senderAsUIE = sender.as<winrt::UIElement>())
            {
                Select(repeater.GetElementIndex(senderAsUIE));
            }
        }
    }
}

void RadioButtons::OnChildUnchecked(const winrt::IInspectable& sender, const winrt::RoutedEventArgs&)
{
    if (!m_currentlySelecting)
    {
        if (auto const repeater = m_repeater.get())
        {
            if (auto const senderAsUIE = sender.as<winrt::UIElement>())
            {
                if (m_selectedIndex == repeater.GetElementIndex(senderAsUIE))
                {
                    Select(-1);
                }
            }
        }
    }
}

bool RadioButtons::MoveFocusNext()
{
    return MoveFocus(1);
}

bool RadioButtons::MoveFocusPrevious()
{
    return MoveFocus(-1);
}

bool RadioButtons::MoveFocus(int indexIncrement)
{
    if (auto const repeater = m_repeater.get())
    {
        if (auto const focusedElement = winrt::FocusManager::GetFocusedElement(XamlRoot()).try_as<winrt::UIElement>())
        {
            auto focusedIndex = repeater.GetElementIndex(focusedElement);
            
            if (focusedIndex >= 0)
            {
                focusedIndex += indexIncrement;
                auto const itemCount = repeater.ItemsSourceView().Count();
                while (focusedIndex >= 0 && focusedIndex < itemCount)
                {
                    if (auto const item = repeater.TryGetElement(focusedIndex))
                    {
                        if (item.Focus(winrt::FocusState::Programmatic))
                        {
                            return true;
                        }
                    }
                    focusedIndex += indexIncrement;
                }
            }
        }
    }
    return false;
}

void RadioButtons::OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    winrt::IDependencyProperty property = args.Property();

    if (property == s_ItemsProperty || property == s_ItemsSourceProperty)
    {
        UpdateItemsSource();
    }
    else if (property == s_SelectedIndexProperty)
    {
        UpdateSelectedIndex();
    }
    else if (property == s_SelectedItemProperty)
    {
        UpdateSelectedItem();
    }
    else if (property == s_ItemTemplateProperty)
    {
        UpdateItemTemplate();
    }
}

void RadioButtons::OnIsEnabledChanged(const winrt::IInspectable&, const winrt::DependencyPropertyChangedEventArgs&)
{
    UpdateVisualStateForIsEnabledChange();
}

winrt::UIElement RadioButtons::ContainerFromIndex(int index)
{
    if (auto const repeater = m_repeater.get())
    {
        return repeater.TryGetElement(index);
    }
    return nullptr;
}

void RadioButtons::UpdateItemsSource()
{
    Select(-1);
    m_itemsSourceChanged.revoke();
    if (auto const repeater = m_repeater.get())
    {
        repeater.ItemsSource(GetItemsSource());

        if (auto const itemsSourceView = repeater.ItemsSourceView())
        {
            m_itemsSourceChanged = itemsSourceView.CollectionChanged(winrt::auto_revoke, { this, &RadioButtons::OnRepeaterCollectionChanged });
        }
    }
}

winrt::IInspectable RadioButtons::GetItemsSource()
{
    if (auto const itemsSource = ItemsSource())
    {
        return itemsSource;
    }
    else
    {
        return Items();
    }
}

void RadioButtons::UpdateSelectedIndex()
{
    if (!m_currentlySelecting)
    {
        Select(SelectedIndex());
    }
    else if (m_raisingSelectionChanged)
    {
        m_selectionSetBySelectionChangedHandler = SelectionSetBySelectionChangedHandler::Index;
    }
}

void RadioButtons::UpdateSelectedItem()
{
    if (!m_currentlySelecting)
    {
        if (auto const repeater = m_repeater.get())
        {
            if (auto const itemsSourceView = repeater.ItemsSourceView())
            {
                Select(itemsSourceView.IndexOf(SelectedItem()));
            }
        }
    }
    else if (m_raisingSelectionChanged)
    {
        m_selectionSetBySelectionChangedHandler = SelectionSetBySelectionChangedHandler::Item;
    }
}

void RadioButtons::UpdateItemTemplate()
{
    m_radioButtonsElementFactory->UserElementFactory(ItemTemplate());
}

void RadioButtons::UpdateVisualStateForIsEnabledChange()
{
    winrt::VisualStateManager::GoToState(*this, IsEnabled() ? L"Normal" : L"Disabled", false);
}

// Test Hooks helpers, only function when m_testHooksEnabled == true
void RadioButtons::SetTestHooksEnabled(bool enabled)
{
    if (m_testHooksEnabled != enabled)
    {
        m_testHooksEnabled = enabled;
        if (enabled)
        {
            AttachToLayoutChanged();
        }
        else
        {
            DetatchFromLayoutChanged();
        }
    }
}

RadioButtons::~RadioButtons()
{
    if (m_layoutChangedToken)
    {
        if (auto const layout = GetLayout())
        {
            layout->LayoutChanged(m_layoutChangedToken);
            m_layoutChangedToken = { 0 };
        }
    }
}

void RadioButtons::OnLayoutChanged(const winrt::ColumnMajorUniformToLargestGridLayout&, const winrt::IInspectable&)
{
#ifdef DBG
    RadioButtonsTestHooks::NotifyLayoutChanged(*this);
#endif
}

int RadioButtons::GetRows()
{
    if (auto const layout = GetLayout())
    {
        return layout->GetRows();
    }
    return -1;
}

int RadioButtons::GetColumns()
{
    if (auto const layout = GetLayout())
    {
        return layout->GetColumns();
    }
    return -1;
}

int RadioButtons::GetLargerColumns()
{
    if (auto const layout = GetLayout())
    {
        return layout->GetLargerColumns();
    }
    return -1;
}


void RadioButtons::AttachToLayoutChanged()
{
    if (auto const layout = GetLayout())
    {
        layout->SetTestHooksEnabled(true);
        m_layoutChangedToken = layout->LayoutChanged({ this, &RadioButtons::OnLayoutChanged });
    }
}

void RadioButtons::DetatchFromLayoutChanged()
{
    if (auto const layout = GetLayout())
    {
        layout->SetTestHooksEnabled(false);
        layout->LayoutChanged(m_layoutChangedToken);
        m_layoutChangedToken = { 0 };
    }
}

com_ptr<ColumnMajorUniformToLargestGridLayout> RadioButtons::GetLayout()
{
    if (auto const repeater = m_repeater.get())
    {
        if (auto const layout = repeater.Layout())
        {
            if (auto const customLayout = layout.try_as<winrt::ColumnMajorUniformToLargestGridLayout>())
            {
                return winrt::get_self<ColumnMajorUniformToLargestGridLayout>(customLayout)->get_strong();
            }
        }
    }
    return nullptr;
}
