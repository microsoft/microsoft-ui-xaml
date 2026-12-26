// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "Expander.h"
#include "RuntimeProfiler.h"
#include "ResourceAccessor.h"
#include "ExpanderAutomationPeer.h"
#include "Utils.h"
#include "winnls.h"

static constexpr auto c_expanderHeader = L"ExpanderHeader"sv;
static constexpr auto c_expanderContent = L"ExpanderContent"sv;
static constexpr auto c_expanderContentClip = L"ExpanderContentClip"sv;

Expander::Expander()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_Expander);

    SetDefaultStyleKey(this);

    SetValue(s_TemplateSettingsProperty, winrt::make<::ExpanderTemplateSettings>());
}

winrt::AutomationPeer Expander::OnCreateAutomationPeer()
{
    return winrt::make<ExpanderAutomationPeer>(*this);
}

void Expander::OnApplyTemplate()
{
    winrt::IControlProtected controlProtected{ *this };

    if (auto toggleButton = GetTemplateChildT<winrt::Control>(c_expanderHeader, *this))
    {
        // We will do 2 things with the toggle button's peer:
        // 1. Set the events source of the toggle button peer to
        // the expander's automation peer. This is is because we
        // don't want to announce the toggle button's on/off property
        // changes, but the expander's expander/collapse property changes
        // (or on the events source that's set, if it's set) and
        //
        // 2. Set the expander's automation properties name to the
        // toggleButton's in case the expander doesn't have one. This just follows
        // what WPF does.
        if (winrt::AutomationPeer toggleButtonPeer = winrt::FrameworkElementAutomationPeer::FromElement(toggleButton))
        {
            // 1. Set the events source of the toggle button peer to the expander's.
            if (winrt::AutomationPeer expanderPeer = winrt::FrameworkElementAutomationPeer::FromElement(*this))
            {
                auto expanderEventsSource = expanderPeer.EventsSource() != nullptr ?
                    expanderPeer.EventsSource() :
                    expanderPeer;
                toggleButtonPeer.EventsSource(expanderEventsSource);
            }

            // 2. If the expander doesn't have any AutomationProperties.Name set,
            // we will try setting one based on the header. This is how
            // WPF's expanders work.
            if (winrt::AutomationProperties::GetName(*this).empty()
                && !toggleButtonPeer.GetNameCore().empty())
            {
                winrt::AutomationProperties::SetName(*this, toggleButtonPeer.GetNameCore());
            }
        }
    }

    if (auto expanderContentClip = GetTemplateChildT<winrt::Border>(c_expanderContentClip, *this))
    {
        auto visual = winrt::ElementCompositionPreview::GetElementVisual(expanderContentClip);
        visual.Clip(visual.Compositor().CreateInsetClip());
    }

    if (auto expanderContent = GetTemplateChildT<winrt::Border>(c_expanderContent, *this))
    {
        m_expanderContentSizeChangedRevoker = expanderContent.SizeChanged(winrt::auto_revoke, { this, &Expander::OnContentSizeChanged });
    }

    UpdateExpandState(false);
    UpdateExpandDirection(false);
}

void Expander::OnContentSizeChanged(const winrt::IInspectable&, const winrt::SizeChangedEventArgs& args)
{
    const auto templateSettings = winrt::get_self<::ExpanderTemplateSettings>(TemplateSettings());

    auto const height = args.NewSize().Height;
    templateSettings->ContentHeight(height);
    templateSettings->NegativeContentHeight(-1 * static_cast<double>(height));

    if (ExpanderTemplateSettingsProperties::s_ContentWidthProperty)
    {
        auto const width = args.NewSize().Width;
        templateSettings->ContentWidth(width);
        templateSettings->NegativeContentWidth(-1 * static_cast<double>(width));
    }
}


void Expander::RaiseExpandingEvent(const winrt::Expander& container)
{
    m_expandingEventSource(*this, nullptr);
}

void Expander::RaiseCollapsedEvent(const winrt::Expander& container)
{
    m_collapsedEventSource(*this, nullptr);
}

void Expander::OnIsExpandedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& /*args*/)
{
    const auto isExpanded = IsExpanded();

    if (isExpanded)
    {
        RaiseExpandingEvent(*this);
    }
    else
    {
        // Available for a 'Collapsing' event
    }

    UpdateExpandState(true);

    if (isExpanded)
    {
        // Available for an 'Expanded' event
    }
    else
    {
        RaiseCollapsedEvent(*this);
    }
}

void Expander::OnExpandDirectionPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& /*args*/)
{
    UpdateExpandDirection(true);
    UpdateExpandState(false, false /* raiseAutomationEvent */);
}

void Expander::UpdateExpandDirection(bool useTransitions)
{
    const auto direction = ExpandDirection();
    switch (direction)
    {
    case winrt::ExpandDirection::Down:
        winrt::VisualStateManager::GoToState(*this, L"Down", useTransitions);
        break;
    case winrt::ExpandDirection::Up:
        winrt::VisualStateManager::GoToState(*this, L"Up", useTransitions);
        break;
    case winrt::ExpandDirection::Left:
        winrt::VisualStateManager::GoToState(*this, L"Left", useTransitions);
        break;
    case winrt::ExpandDirection::Right:
        winrt::VisualStateManager::GoToState(*this, L"Right", useTransitions);
        break;
    }
}

void Expander::UpdateExpandState(bool useTransitions, bool raiseAutomationEvent)
{
    const auto isExpanded = IsExpanded();
    const auto direction = ExpandDirection();

    if (isExpanded)
    {
        switch (direction)
        {
        case winrt::ExpandDirection::Down:
            winrt::VisualStateManager::GoToState(*this, L"ExpandDown", useTransitions);
            break;
        case winrt::ExpandDirection::Up:
            winrt::VisualStateManager::GoToState(*this, L"ExpandUp", useTransitions);
            break;
        case winrt::ExpandDirection::Left:
            winrt::VisualStateManager::GoToState(*this, L"ExpandLeft", useTransitions);
            break;
        case winrt::ExpandDirection::Right:
            winrt::VisualStateManager::GoToState(*this, L"ExpandRight", useTransitions);
            break;
        }
    }
    else
    {
        switch (direction)
        {
        case winrt::ExpandDirection::Down:
            winrt::VisualStateManager::GoToState(*this, L"CollapseUp", useTransitions);
            break;
        case winrt::ExpandDirection::Up:
            winrt::VisualStateManager::GoToState(*this, L"CollapseDown", useTransitions);
            break;
        case winrt::ExpandDirection::Left:
            winrt::VisualStateManager::GoToState(*this, L"CollapseRight", useTransitions);
            break;
        case winrt::ExpandDirection::Right:
            winrt::VisualStateManager::GoToState(*this, L"CollapseLeft", useTransitions);
            break;
        }
    }

    if (raiseAutomationEvent)
    {
        if (winrt::AutomationPeer peer = winrt::FrameworkElementAutomationPeer::FromElement(*this))
        {
            auto expanderPeer = peer.as<ExpanderAutomationPeer>();
            expanderPeer->RaiseExpandCollapseAutomationEvent(
                isExpanded ?
                winrt::ExpandCollapseState::Expanded :
                winrt::ExpandCollapseState::Collapsed
            );
        }
    }
}
