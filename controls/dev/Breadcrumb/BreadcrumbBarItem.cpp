// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "BreadcrumbBarItem.h"
#include "RuntimeProfiler.h"
#include "ResourceAccessor.h"
#include "ItemTemplateWrapper.h"
#include "BreadcrumbBar.h"
#include "BreadcrumbBarItemAutomationPeer.h"

namespace winrt::Microsoft::UI::Xaml::Controls
{
    CppWinRTActivatableClassWithBasicFactory(BreadcrumbBarItem)
}

#include "BreadcrumbBarItem.g.cpp"

BreadcrumbBarItem::BreadcrumbBarItem()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_BreadcrumbBarItem);

    SetDefaultStyleKey(this);
}

BreadcrumbBarItem::~BreadcrumbBarItem()
{
    RevokeListeners();
}

void BreadcrumbBarItem::HookListeners(bool forEllipsisDropDownItem)
{
    if (!m_childPreviewKeyDownToken.value)
    {
        m_childPreviewKeyDownToken = PreviewKeyDown({ this, &BreadcrumbBarItem::OnChildPreviewKeyDown });
    }

    if (forEllipsisDropDownItem)
    {
        if (!m_isEnabledChangedRevoker)
        {
            m_isEnabledChangedRevoker = IsEnabledChanged(winrt::auto_revoke, { this,  &BreadcrumbBarItem::OnIsEnabledChanged });
        }
    }
    else if (!m_flowDirectionChangedToken.value)
    {
        m_flowDirectionChangedToken.value = RegisterPropertyChangedCallback(winrt::FrameworkElement::FlowDirectionProperty(), { this, &BreadcrumbBarItem::OnFlowDirectionChanged });
    }
}

void BreadcrumbBarItem::RevokeListeners()
{
    if (m_flowDirectionChangedToken.value)
    {
        UnregisterPropertyChangedCallback(winrt::FrameworkElement::FlowDirectionProperty(), m_flowDirectionChangedToken.value);
        m_flowDirectionChangedToken.value = 0;
    }

    if (m_childPreviewKeyDownToken.value)
    {
        PreviewKeyDown(m_childPreviewKeyDownToken);
        m_childPreviewKeyDownToken.value = 0;
    }

    m_keyDownRevoker.revoke();
}

void BreadcrumbBarItem::RevokePartsListeners()
{
    m_buttonLoadedRevoker.revoke();
    m_buttonClickRevoker.revoke();
    m_ellipsisRepeaterElementPreparedRevoker.revoke();
    m_ellipsisRepeaterElementIndexChangedRevoker.revoke();
    m_ellipsisFlyoutOpeningRevoker.revoke();
    m_ellipsisFlyoutOpenedRevoker.revoke();
    m_ellipsisFlyoutClosedRevoker.revoke();
    m_isEllipsisFlyoutOpening = false;
    m_isPressedButtonRevoker.revoke();
    m_isPointerOverButtonRevoker.revoke();
    m_isEnabledButtonRevoker.revoke();
}

void BreadcrumbBarItem::OnApplyTemplate()
{
    __super::OnApplyTemplate();

    if (m_isEllipsisDropDownItem)
    {
        UpdateEllipsisDropDownItemCommonVisualState(false /*useTransitions*/);
    }
    else
    {
        RevokePartsListeners();
        winrt::IControlProtected controlProtected{ *this };

        if (m_isEllipsisItem)
        {
            m_ellipsisFlyout.set(GetTemplateChildT<winrt::Flyout>(s_itemEllipsisFlyoutPartName, controlProtected));
        }

        m_button.set(GetTemplateChildT<winrt::Button>(s_itemButtonPartName, controlProtected));

        if (const auto& button = m_button.get())
        {
            m_buttonLoadedRevoker = button.Loaded(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnLoadedEvent });

            m_isPressedButtonRevoker = RegisterPropertyChanged(button, winrt::ButtonBase::IsPressedProperty(), { this, &BreadcrumbBarItem::OnVisualPropertyChanged });
            m_isPointerOverButtonRevoker = RegisterPropertyChanged(button, winrt::ButtonBase::IsPointerOverProperty(), { this, &BreadcrumbBarItem::OnVisualPropertyChanged });
            m_isEnabledButtonRevoker = RegisterPropertyChanged(button, winrt::Control::IsEnabledProperty(), { this, &BreadcrumbBarItem::OnVisualPropertyChanged });
        }

        UpdateButtonCommonVisualState(false /*useTransitions*/);
        UpdateInlineItemTypeVisualState(false /*useTransitions*/);
    }

    UpdateItemTypeVisualState();
}

void BreadcrumbBarItem::OnLoadedEvent(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    m_buttonLoadedRevoker.revoke();

    if (auto button = m_button.get())
    {
        m_buttonClickRevoker.revoke();
        if (m_isEllipsisItem)
        {
            m_buttonClickRevoker = button.Click(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnEllipsisItemClick });
        }
        else
        {
            m_buttonClickRevoker = button.Click(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnBreadcrumbBarItemClick });
        }
    }

    if (m_isEllipsisItem)
    {
        SetPropertiesForEllipsisItem();
    }
    else if (m_isLastItem)
    {
        SetPropertiesForLastItem();
    }
    else
    {
        ResetVisualProperties();
    }
}

void BreadcrumbBarItem::SetParentBreadcrumb(const winrt::BreadcrumbBar& parent)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    m_parentBreadcrumb = winrt::make_weak(parent);
}

void BreadcrumbBarItem::SetEllipsisDropDownItemDataTemplate(const winrt::IInspectable& newDataTemplate)
{
    if (auto const& dataTemplate = newDataTemplate.try_as<winrt::IElementFactory>())
    {
        m_ellipsisDropDownItemDataTemplate.set(dataTemplate);
    }
    else if (!newDataTemplate)
    {
        m_ellipsisDropDownItemDataTemplate.set(nullptr);
    }
}

void BreadcrumbBarItem::SetIndex(const uint32_t index)
{
    m_index = index;
}

void BreadcrumbBarItem::SetIsEllipsisDropDownItem(bool isEllipsisDropDownItem)
{
    m_isEllipsisDropDownItem = isEllipsisDropDownItem;

    HookListeners(m_isEllipsisDropDownItem);

    UpdateItemTypeVisualState();
}

void BreadcrumbBarItem::RaiseItemClickedEvent(const winrt::IInspectable& content, const uint32_t index)
{
    if (const auto& breadcrumb = m_parentBreadcrumb.get())
    {
        auto breadcrumbImpl = winrt::get_self<BreadcrumbBar>(breadcrumb);
        breadcrumbImpl->RaiseItemClickedEvent(content, index);
    }
}

void BreadcrumbBarItem::OnBreadcrumbBarItemClick(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    if (!IsEnabled())
    {
        return;
    }

    RaiseItemClickedEvent(Content(), m_index - 1);
}

void BreadcrumbBarItem::OnFlyoutElementPreparedEvent(winrt::ItemsRepeater sender, winrt::ItemsRepeaterElementPreparedEventArgs args)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    if (const auto& ellipsisDropDownItem = args.Element().try_as<winrt::BreadcrumbBarItem>())
    {
        if (const auto ellipsisDropDownItemImpl = TryGetSelf<BreadcrumbBarItem>(ellipsisDropDownItem))
        {
            ellipsisDropDownItemImpl->SetIsEllipsisDropDownItem(true /*isEllipsisDropDownItem*/);
        }
    }

    UpdateFlyoutIndex(args.Element(), args.Index());
}

void BreadcrumbBarItem::OnFlyoutElementIndexChangedEvent(const winrt::ItemsRepeater&, const winrt::ItemsRepeaterElementIndexChangedEventArgs& args)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    UpdateFlyoutIndex(args.Element(), args.NewIndex());
}

void BreadcrumbBarItem::OnFlowDirectionChanged(winrt::DependencyObject const&, winrt::DependencyProperty const&)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    UpdateInlineItemTypeVisualState(true /*useTransitions*/);
}

void BreadcrumbBarItem::OnChildPreviewKeyDown(const winrt::IInspectable& sender, const winrt::KeyRoutedEventArgs& args)
{
    if (m_isEllipsisDropDownItem)
    {
        if (args.Key() == winrt::VirtualKey::Enter || args.Key() == winrt::VirtualKey::Space)
        {
            this->OnClickEvent(sender, nullptr);
            args.Handled(true);
        }
    }
    else if (args.Key() == winrt::VirtualKey::Enter || args.Key() == winrt::VirtualKey::Space)
    {
        if (m_isEllipsisItem)
        {
            OnEllipsisItemClick(nullptr, nullptr);
        }
        else
        {
            OnBreadcrumbBarItemClick(nullptr, nullptr);
        }
        args.Handled(true);
    }
}

void BreadcrumbBarItem::OnIsEnabledChanged(
    const winrt::IInspectable&,
    const winrt::DependencyPropertyChangedEventArgs&)
{
    if (m_isEllipsisDropDownItem)
    {
        UpdateEllipsisDropDownItemCommonVisualState(true /*useTransitions*/);
    }
    else if (!IsEnabled())
    {
        // The overflow popup is outside our visual tree, so its rows stay enabled.
        CloseFlyout();
    }
}

void BreadcrumbBarItem::UpdateFlyoutIndex(const winrt::UIElement& element, const uint32_t index)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    if (auto const& ellipsisItemsRepeater = m_ellipsisItemsRepeater.get())
    {
        if (auto const& itemSourceView = ellipsisItemsRepeater.ItemsSourceView())
        {
            const uint32_t itemCount = itemSourceView.Count();

            if (const auto ellipsisDropDownItemImpl = TryGetImplementation<BreadcrumbBarItem>(element))
            {
                ellipsisDropDownItemImpl->SetEllipsisItem(*this);
                ellipsisDropDownItemImpl->SetIndex(itemCount - index);
            }

            element.SetValue(winrt::AutomationProperties::PositionInSetProperty(), box_value(index + 1));
            element.SetValue(winrt::AutomationProperties::SizeOfSetProperty(), box_value(itemCount));
        }
    }
}

winrt::IInspectable BreadcrumbBarItem::CloneEllipsisItemSource(const winrt::Collections::IVector<winrt::IInspectable>& ellipsisItemsSource)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    // A copy of the hidden elements array in BreadcrumbLayout is created
    // to avoid getting a Layout cycle exception
    auto newItemsSource = winrt::make<Vector<winrt::IInspectable>>();

    // The new list contains all the elements in reverse order
    const int itemsSourceSize = ellipsisItemsSource.Size();
    if(itemsSourceSize > 0)
    {
        for (int i = itemsSourceSize - 1; i >= 0; --i)
        {
            const auto& item = ellipsisItemsSource.GetAt(i);
            newItemsSource.Append(item);
        }
    }

    return newItemsSource;
}

void BreadcrumbBarItem::OpenFlyout()
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    if (auto flyout = m_ellipsisFlyout.get())
    {
        winrt::FlyoutShowOptions options{};
        flyout.ShowAt(*this, options);
    }
}

void BreadcrumbBarItem::CloseFlyout()
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    if (auto flyout = m_ellipsisFlyout.get())
    {
        // Hide() also cancels an opening flyout, but on an idle one it still raises Closing
        // and plays the hide sound.
        if (flyout.IsOpen() || m_isEllipsisFlyoutOpening)
        {
            m_isEllipsisFlyoutOpening = false;
            flyout.Hide();
        }
    }
}

void BreadcrumbBarItem::OnEllipsisFlyoutOpenedOrClosed(const winrt::IInspectable&, const winrt::IInspectable&)
{
    m_isEllipsisFlyoutOpening = false;
}

void BreadcrumbBarItem::OnVisualPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    UpdateButtonCommonVisualState(true /*useTransitions*/);
}

void BreadcrumbBarItem::UpdateItemTypeVisualState()
{
    winrt::VisualStateManager::GoToState(*this, m_isEllipsisDropDownItem ? s_ellipsisDropDownStateName : s_inlineStateName, false /*useTransitions*/);
}

void BreadcrumbBarItem::UpdateEllipsisDropDownItemCommonVisualState(bool useTransitions)
{
    MUX_ASSERT(m_isEllipsisDropDownItem);

    hstring commonVisualStateName;

    if (!IsEnabled())
    {
        commonVisualStateName = s_disabledStateName;
    }
    else if (m_isPressed)
    {
        commonVisualStateName = s_pressedStateName;
    }
    else if (m_isPointerOver)
    {
        commonVisualStateName = s_pointerOverStateName;
    }
    else
    {
        commonVisualStateName = s_normalStateName;
    }

    winrt::VisualStateManager::GoToState(*this, commonVisualStateName, useTransitions);
}

void BreadcrumbBarItem::UpdateInlineItemTypeVisualState(bool useTransitions)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    const bool isLeftToRight = (FlowDirection() == winrt::FlowDirection::LeftToRight);
    hstring visualStateName;

    if (m_isEllipsisItem)
    {
        if (isLeftToRight)
        {
            visualStateName = s_ellipsisStateName;
        }
        else
        {
            visualStateName = s_ellipsisRTLStateName;
        }
    }
    else if (m_isLastItem)
    {
        visualStateName = s_lastItemStateName;
    }
    else if (isLeftToRight)
    {
        visualStateName = s_defaultStateName;
    }
    else
    {
        visualStateName = s_defaultRTLStateName;
    }

    winrt::VisualStateManager::GoToState(*this, visualStateName, useTransitions);
}

void BreadcrumbBarItem::UpdateButtonCommonVisualState(bool useTransitions)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    if (const auto& button = m_button.get())
    {
        hstring commonVisualStateName = L"";

        // If is last item: place Current as prefix for visual state
        if (m_isLastItem)
        {
            commonVisualStateName = s_currentStateName;
        }

        if (!button.IsEnabled())
        {
            commonVisualStateName = commonVisualStateName + s_disabledStateName;
        }
        else if (button.IsPressed())
        {
            commonVisualStateName = commonVisualStateName + s_pressedStateName;
        }
        else if (button.IsPointerOver())
        {
            commonVisualStateName = commonVisualStateName + s_pointerOverStateName;
        }
        else
        {
            commonVisualStateName = commonVisualStateName + s_normalStateName;
        }

        winrt::VisualStateManager::GoToState(button, commonVisualStateName, useTransitions);
    }
}

void BreadcrumbBarItem::OnEllipsisItemClick(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    if (!IsEnabled())
    {
        return;
    }

    if (const auto& breadcrumb = m_parentBreadcrumb.get())
    {
        if (const auto breadcrumbImpl = TryGetImplementation<BreadcrumbBar>(breadcrumb))
        {
            const auto& hiddenElements = CloneEllipsisItemSource(breadcrumbImpl->HiddenElements());

            if (const auto& dataTemplate = m_ellipsisDropDownItemDataTemplate.get())
            {
                m_ellipsisElementFactory->UserElementFactory(dataTemplate);
            }

            if (const auto& flyoutRepeater = m_ellipsisItemsRepeater.get())
            {
                flyoutRepeater.ItemsSource(hiddenElements);
            }

            OpenFlyout();
        }
    }
}

void BreadcrumbBarItem::SetPropertiesForLastItem()
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    m_isEllipsisItem = false;
    m_isLastItem = true;

    UpdateButtonCommonVisualState(false /*useTransitions*/);
    UpdateInlineItemTypeVisualState(false /*useTransitions*/);
}

void BreadcrumbBarItem::ResetVisualProperties()
{
    if (m_isEllipsisDropDownItem)
    {
        UpdateEllipsisDropDownItemCommonVisualState(false /*useTransitions*/);
    }
    else
    {
        m_isEllipsisItem = false;
        m_isLastItem = false;

        // Hide now: FlyoutBase only hides it later, from the item's Unloaded event.
        CloseFlyout();

        if (const auto& button = m_button.get())
        {
            button.Flyout(nullptr);
        }
        m_ellipsisFlyoutOpeningRevoker.revoke();
        m_ellipsisFlyoutOpenedRevoker.revoke();
        m_ellipsisFlyoutClosedRevoker.revoke();
        m_ellipsisFlyout.set(nullptr);
        m_ellipsisItemsRepeater.set(nullptr);
        m_ellipsisElementFactory = nullptr;

        UpdateButtonCommonVisualState(false /*useTransitions*/);
        UpdateInlineItemTypeVisualState(false /*useTransitions*/);
    }
}

void BreadcrumbBarItem::InstantiateFlyout()
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    // Only if the element has been created visually, instantiate the flyout
    if (const auto& button = m_button.get())
    {
        if (const auto& ellipsisFlyout = m_ellipsisFlyout.get())
        {
            // Create ItemsRepeater and set the DataTemplate
            const auto& ellipsisItemsRepeater = winrt::ItemsRepeater();
            ellipsisItemsRepeater.Name(s_ellipsisItemsRepeaterPartName);
            winrt::AutomationProperties::SetName(ellipsisItemsRepeater, ResourceAccessor::GetLocalizedStringResource(SR_AutomationNameEllipsisBreadcrumbBarItem));
            ellipsisItemsRepeater.HorizontalAlignment(winrt::HorizontalAlignment::Stretch);

            ellipsisItemsRepeater.Layout(winrt::StackLayout());

            m_ellipsisElementFactory = winrt::make_self<BreadcrumbElementFactory>();
            ellipsisItemsRepeater.ItemTemplate(*m_ellipsisElementFactory);

            if (const auto& dataTemplate = m_ellipsisDropDownItemDataTemplate.get())
            {
                m_ellipsisElementFactory->UserElementFactory(dataTemplate);
            }

            m_ellipsisRepeaterElementPreparedRevoker = ellipsisItemsRepeater.ElementPrepared(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnFlyoutElementPreparedEvent });
            m_ellipsisRepeaterElementIndexChangedRevoker = ellipsisItemsRepeater.ElementIndexChanged(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnFlyoutElementIndexChangedEvent });
            m_ellipsisFlyoutOpeningRevoker = ellipsisFlyout.Opening(winrt::auto_revoke,
                [weakThis = winrt::make_weak(static_cast<winrt::BreadcrumbBarItem>(*this))](const winrt::IInspectable& sender, const winrt::IInspectable&)
                {
                    if (const auto strongThis = weakThis.get())
                    {
                        if (strongThis.IsEnabled())
                        {
                            winrt::get_self<BreadcrumbBarItem>(strongThis)->m_isEllipsisFlyoutOpening = true;
                        }
                        else if (const auto flyout = sender.try_as<winrt::FlyoutBase>())
                        {
                            flyout.Hide();
                        }
                    }
                });
            m_ellipsisFlyoutOpenedRevoker = ellipsisFlyout.Opened(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnEllipsisFlyoutOpenedOrClosed });
            m_ellipsisFlyoutClosedRevoker = ellipsisFlyout.Closed(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnEllipsisFlyoutOpenedOrClosed });

            m_ellipsisItemsRepeater.set(ellipsisItemsRepeater);

            // Name the flyout after the ellipsis button unless the template already set one.
            if (ellipsisFlyout.ReadLocalValue(winrt::AutomationProperties::NameProperty()) == winrt::DependencyProperty::UnsetValue())
            {
                winrt::AutomationProperties::SetName(ellipsisFlyout, ResourceAccessor::GetLocalizedStringResource(SR_AutomationNameEllipsisBreadcrumbBarItem));
            }

            // Set the repeater as the content.
            ellipsisFlyout.Content(ellipsisItemsRepeater);
            ellipsisFlyout.Placement(winrt::FlyoutPlacementMode::Bottom);

            m_ellipsisFlyout.set(ellipsisFlyout);
        }
    }
}

void BreadcrumbBarItem::SetPropertiesForEllipsisItem()
{
    MUX_ASSERT(!m_isEllipsisDropDownItem);

    m_isEllipsisItem = true;
    m_isLastItem = false;

    if (!m_isEnabledChangedRevoker)
    {
        m_isEnabledChangedRevoker = IsEnabledChanged(winrt::auto_revoke, { this, &BreadcrumbBarItem::OnIsEnabledChanged });
    }

    InstantiateFlyout();

    UpdateButtonCommonVisualState(false /*useTransitions*/);
    UpdateInlineItemTypeVisualState(false /*useTransitions*/);
}

void BreadcrumbBarItem::SetEllipsisItem(const winrt::BreadcrumbBarItem& ellipsisItem)
{
    MUX_ASSERT(m_isEllipsisDropDownItem);

    m_ellipsisItem.set(ellipsisItem);
}

bool BreadcrumbBarItem::IsEllipsisItemEnabled()
{
    if (!m_isEllipsisDropDownItem)
    {
        return true;
    }

    const auto ellipsisItem = m_ellipsisItem.get();
    return ellipsisItem && ellipsisItem.IsEnabled();
}

winrt::AutomationPeer BreadcrumbBarItem::OnCreateAutomationPeer()
{
    return winrt::make<BreadcrumbBarItemAutomationPeer>(*this);
}

void BreadcrumbBarItem::OnPointerEntered(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerEntered(args);

    if (m_isEllipsisDropDownItem)
    {
        ProcessPointerOver(args);
    }
}

void BreadcrumbBarItem::OnPointerMoved(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerMoved(args);

    if (m_isEllipsisDropDownItem)
    {
        ProcessPointerOver(args);
    }
}

void BreadcrumbBarItem::OnPointerExited(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerExited(args);

    if (m_isEllipsisDropDownItem)
    {
        ProcessPointerCanceled(args);
    }
}

void BreadcrumbBarItem::OnPointerPressed(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerPressed(args);

    if (m_isEllipsisDropDownItem)
    {
        if (IgnorePointerId(args))
        {
            return;
        }

        MUX_ASSERT(!m_isPressed);

        if (args.Pointer().PointerDeviceType() == winrt::PointerDeviceType::Mouse)
        {
            auto pointerProperties = args.GetCurrentPoint(*this).Properties();
            m_isPressed = pointerProperties.IsLeftButtonPressed();
        }
        else
        {
            m_isPressed = true;
        }

        if (m_isPressed)
        {
            UpdateEllipsisDropDownItemCommonVisualState(true /*useTransitions*/);
        }
    }
}

void BreadcrumbBarItem::OnPointerReleased(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerReleased(args);

    if (m_isEllipsisDropDownItem)
    {
        if (IgnorePointerId(args))
        {
            return;
        }

        if (m_isPressed)
        {
            m_isPressed = false;
            UpdateEllipsisDropDownItemCommonVisualState(true /*useTransitions*/);
            OnClickEvent(nullptr, nullptr);
        }
    }
}

void BreadcrumbBarItem::OnPointerCanceled(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerCanceled(args);

    if (m_isEllipsisDropDownItem)
    {
        ProcessPointerCanceled(args);
    }
}

void BreadcrumbBarItem::OnPointerCaptureLost(const winrt::PointerRoutedEventArgs& args)
{
    __super::OnPointerCaptureLost(args);

    if (m_isEllipsisDropDownItem)
    {
        ProcessPointerCanceled(args);
    }
}

void BreadcrumbBarItem::ProcessPointerOver(const winrt::PointerRoutedEventArgs& args)
{
    MUX_ASSERT(m_isEllipsisDropDownItem);

    if (IgnorePointerId(args))
    {
        return;
    }

    if (!m_isPointerOver)
    {
        m_isPointerOver = true;
        UpdateEllipsisDropDownItemCommonVisualState(true /*useTransitions*/);
    }
}

void BreadcrumbBarItem::ProcessPointerCanceled(const winrt::PointerRoutedEventArgs& args)
{
    MUX_ASSERT(m_isEllipsisDropDownItem);

    if (IgnorePointerId(args))
    {
        return;
    }

    m_isPressed = false;
    m_isPointerOver = false;
    ResetTrackedPointerId();
    UpdateEllipsisDropDownItemCommonVisualState(true /*useTransitions*/);
}

void BreadcrumbBarItem::ResetTrackedPointerId()
{
    MUX_ASSERT(m_isEllipsisDropDownItem);

    m_trackedPointerId = 0;
}

// Returns False when the provided pointer Id matches the currently tracked Id.
// When there is no currently tracked Id, sets the tracked Id to the provided Id and returns False.
// Returns True when the provided pointer Id does not match the currently tracked Id.
bool BreadcrumbBarItem::IgnorePointerId(const winrt::PointerRoutedEventArgs& args)
{
    MUX_ASSERT(m_isEllipsisDropDownItem);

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

void BreadcrumbBarItem::OnClickEvent(const winrt::IInspectable& sender, const winrt::RoutedEventArgs& args)
{
    if (!IsEnabled())
    {
        return;
    }

    if (m_isEllipsisDropDownItem)
    {
        // IsEnabledChanged is raised asynchronously, so the flyout may not have closed yet.
        if (const auto& ellipsisItem = m_ellipsisItem.get(); ellipsisItem && ellipsisItem.IsEnabled())
        {
            // Once an element has been clicked, close the flyout
            if (const auto ellipsisItemImpl = TryGetSelf<BreadcrumbBarItem>(ellipsisItem))
            {
                ellipsisItemImpl->CloseFlyout();
                ellipsisItemImpl->RaiseItemClickedEvent(Content(), m_index - 1);
            }
        }
    }
    else if (m_isEllipsisItem)
    {
        OnEllipsisItemClick(nullptr, nullptr);
    }
    else
    {
        OnBreadcrumbBarItemClick(nullptr, nullptr);
    }
}
