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
static constexpr auto c_expandStatesGroupName = L"ExpandStates"sv;
static constexpr auto c_expandDownStateName = L"ExpandDown"sv;
static constexpr auto c_expandUpStateName = L"ExpandUp"sv;
static constexpr auto c_collapseUpStateName = L"CollapseUp"sv;
static constexpr auto c_collapseDownStateName = L"CollapseDown"sv;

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

    const bool wasExpandTransitionPending = m_isExpandTransitionPending;
    UpdateExpandState(false);
    UpdateExpandDirection(false);

    if (wasExpandTransitionPending && IsExpanded())
    {
        RaiseExpandedEvent(*this);
    }
}

void Expander::OnContentSizeChanged(const winrt::IInspectable&, const winrt::SizeChangedEventArgs& args)
{
    const auto templateSettings = winrt::get_self<::ExpanderTemplateSettings>(TemplateSettings());

    auto const height = args.NewSize().Height;
    templateSettings->ContentHeight(height);
    templateSettings->NegativeContentHeight(-1 * static_cast<double>(height));
}


void Expander::RaiseExpandingEvent(const winrt::Expander& container)
{
    m_expandingEventSource(*this, nullptr);
}

void Expander::RaiseExpandedEvent(const winrt::Expander& container)
{
    m_expandedEventSource(*this, nullptr);
}

void Expander::RaiseCollapsedEvent(const winrt::Expander& container)
{
    m_collapsedEventSource(*this, nullptr);
}

void Expander::CancelPendingExpandTransition()
{
    m_expandStoryboardCompletedRevoker.revoke();
    m_isExpandTransitionPending = false;
    ++m_expandTransitionGeneration;
}

winrt::Storyboard Expander::GetExpandStateStoryboard(std::wstring_view stateName)
{
    if (winrt::VisualTreeHelper::GetChildrenCount(*this) > 0)
    {
        if (auto templateRoot = winrt::VisualTreeHelper::GetChild(*this, 0).try_as<winrt::FrameworkElement>())
        {
            if (auto visualStateGroups = winrt::VisualStateManager::GetVisualStateGroups(templateRoot))
            {
                for (auto const& group : visualStateGroups)
                {
                    if (group.Name() == c_expandStatesGroupName)
                    {
                        if (auto states = group.States())
                        {
                            for (auto const& state : states)
                            {
                                if (state.Name() == stateName)
                                {
                                    return state.Storyboard();
                                }
                            }
                        }
                        break;
                    }
                }
            }
        }
    }
    return nullptr;
}

void Expander::OnIsExpandedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& /*args*/)
{
    const auto isExpanded = IsExpanded();

    if (isExpanded)
    {
        RaiseExpandingEvent(*this);

        // A handler on Expanding may have toggled IsExpanded back to false.
        if (!IsExpanded())
        {
            return;
        }
    }
    else
    {
        // Available for a 'Collapsing' event
    }

    UpdateExpandState(true, isExpanded /* raiseExpandedWhenCompleted */);

    if (!isExpanded)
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

void Expander::UpdateExpandState(bool useTransitions, bool raiseExpandedWhenCompleted)
{
    const auto isExpanded = IsExpanded();
    const auto direction = ExpandDirection();
    const bool effectiveUseTransitions = useTransitions && SharedHelpers::IsAnimationsEnabled();

    CancelPendingExpandTransition();

    std::wstring_view stateName;
    if (isExpanded)
    {
        stateName = (direction == winrt::ExpandDirection::Down) ? c_expandDownStateName : c_expandUpStateName;
    }
    else
    {
        stateName = (direction == winrt::ExpandDirection::Down) ? c_collapseUpStateName : c_collapseDownStateName;
    }

    winrt::Storyboard expandStoryboard{ nullptr };
    const uint64_t expectedGeneration = m_expandTransitionGeneration;

    if (isExpanded && raiseExpandedWhenCompleted && effectiveUseTransitions)
    {
        expandStoryboard = GetExpandStateStoryboard(stateName);
        if (expandStoryboard)
        {
            m_isExpandTransitionPending = true;
            m_expandStoryboardCompletedRevoker = expandStoryboard.Completed(
                winrt::auto_revoke,
                [weakThis = get_weak(), expectedGeneration](auto const&, auto const&)
                {
                    if (auto strongThis = weakThis.get())
                    {
                        if (strongThis->m_isExpandTransitionPending &&
                            strongThis->m_expandTransitionGeneration == expectedGeneration)
                        {
                            strongThis->CancelPendingExpandTransition();
                            if (strongThis->IsExpanded())
                            {
                                strongThis->RaiseExpandedEvent(*strongThis);
                            }
                        }
                    }
                });
        }
    }

    const bool goToStateSucceeded = winrt::VisualStateManager::GoToState(*this, stateName, effectiveUseTransitions);

    if (winrt::AutomationPeer peer = winrt::FrameworkElementAutomationPeer::FromElement(*this))
    {
        auto expanderPeer = peer.as<ExpanderAutomationPeer>();
        expanderPeer->RaiseExpandCollapseAutomationEvent(
            isExpanded ?
            winrt::ExpandCollapseState::Expanded :
            winrt::ExpandCollapseState::Collapsed
        );
    }

    if (isExpanded && raiseExpandedWhenCompleted)
    {
        if (expandStoryboard)
        {
            // If GoToState failed or the storyboard did not remain active (e.g., 0-duration or already filled),
            // raise Expanded immediately if the Completed handler did not already fire synchronously.
            if (m_isExpandTransitionPending &&
                m_expandTransitionGeneration == expectedGeneration &&
                (!goToStateSucceeded || expandStoryboard.GetCurrentState() != winrt::ClockState::Active))
            {
                CancelPendingExpandTransition();
                if (IsExpanded())
                {
                    RaiseExpandedEvent(*this);
                }
            }
        }
        else if (IsExpanded())
        {
            RaiseExpandedEvent(*this);
        }
    }
}
