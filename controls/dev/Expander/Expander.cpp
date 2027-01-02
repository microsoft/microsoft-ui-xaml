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

    m_headerContentChangedRevoker.revoke();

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
        }

        m_headerContentChangedRevoker = RegisterPropertyChanged(toggleButton, winrt::ContentControl::ContentProperty(), [this](auto const&, auto const&) { OnHeaderChanged(); });
    }

    // 2. If the expander doesn't have any AutomationProperties.Name set,
    // we will try setting one based on the header. This is how
    // WPF's expanders work.
    OnHeaderChanged();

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
}

void Expander::OnHeaderChanged()
{
    m_headerTextChangedRevoker.revoke();

    const auto toggleButton = GetTemplateChildT<winrt::ContentControl>(c_expanderHeader, *this);
    if (const auto textBlock = toggleButton ? toggleButton.Content().try_as<winrt::TextBlock>() : nullptr)
    {
        m_headerTextChangedRevoker = RegisterPropertyChanged(textBlock, winrt::TextBlock::TextProperty(), [this](auto const&, auto const&) { UpdateAutomationName(); });
    }

    UpdateAutomationName();
}

void Expander::UpdateAutomationName()
{
    // A binding from the app counts too, also while it has no data yet.
    if (!HasAutomationNameFromApp() && !ReadLocalValue(winrt::AutomationProperties::NameProperty()).try_as<winrt::BindingExpressionBase>())
    {
        // A string of our own, because the app can use the one from its header for the name, too.
        const auto headerText = GetHeaderText();
        const auto oldName = std::exchange(m_automationName, winrt::hstring{ headerText.c_str(), headerText.size() });

        if (!m_automationName.empty())
        {
            winrt::AutomationProperties::SetName(*this, m_automationName);
        }
        else if (!oldName.empty())
        {
            ClearValue(winrt::AutomationProperties::NameProperty());
        }
    }
}

bool Expander::HasAutomationNameFromApp()
{
    // Compare the string itself and not its words, because the app can use the words of the header.
    const auto name = winrt::AutomationProperties::GetName(*this);
    return !name.empty() && winrt::get_abi(name) != winrt::get_abi(m_automationName);
}

winrt::hstring Expander::GetHeaderText()
{
    const auto toggleButton = GetTemplateChildT<winrt::Control>(c_expanderHeader, *this);

    // FromElement gives no peer for a collapsed element, and drops the one that has our events source. So the last text stays.
    if (toggleButton && toggleButton.Visibility() == winrt::Visibility::Collapsed)
    {
        return m_automationName;
    }

    const auto toggleButtonPeer = toggleButton ? winrt::FrameworkElementAutomationPeer::FromElement(toggleButton) : nullptr;
    return toggleButtonPeer ? toggleButtonPeer.GetName() : winrt::hstring{};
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
    }
}

void Expander::UpdateExpandState(bool useTransitions)
{
    const auto isExpanded = IsExpanded();
    const auto direction = ExpandDirection();

    if (isExpanded)
    {
        if (direction == winrt::ExpandDirection::Down)
        {
            winrt::VisualStateManager::GoToState(*this, L"ExpandDown", useTransitions);
        }
        else
        {
            winrt::VisualStateManager::GoToState(*this, L"ExpandUp", useTransitions);
        }
    }
    else
    {
        if (direction == winrt::ExpandDirection::Down)
        {
            winrt::VisualStateManager::GoToState(*this, L"CollapseUp", useTransitions);
        }
        else
        {
            winrt::VisualStateManager::GoToState(*this, L"CollapseDown", useTransitions);
        }
    }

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
