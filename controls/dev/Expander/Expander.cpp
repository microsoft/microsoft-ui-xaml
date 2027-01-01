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
    m_lastExpandStateName = {};
    m_stateBeforeLastExpandState = {};
    UpdateExpandDirection(false);
    UpdateExpandState(false /* useTransitions */, wasExpandTransitionPending && IsExpanded() /* raiseExpandedWhenCompleted */);
}

bool Expander::IsInLiveTree() const
{
    if (IsLoaded())
    {
        return true;
    }

    auto xamlRoot = XamlRoot();
    if (!xamlRoot)
    {
        return false;
    }

    auto rootContent = xamlRoot.Content();
    winrt::DependencyObject current = *this;
    while (current)
    {
        if (current == rootContent)
        {
            return true;
        }
        current = winrt::VisualTreeHelper::GetParent(current);
    }

    // Content hosted inside an open Popup (such as Flyout or ContentDialog) is live
    // even though its visual parent chain does not reach XamlRoot.Content.
    auto openPopups = winrt::VisualTreeHelper::GetOpenPopupsForXamlRoot(xamlRoot);
    if (openPopups && openPopups.Size() > 0)
    {
        current = *this;
        while (current)
        {
            for (auto const& popup : openPopups)
            {
                if (popup.IsOpen() && (current == popup || current == popup.Child()))
                {
                    return true;
                }
            }
            current = winrt::VisualTreeHelper::GetParent(current);
        }
    }

    return false;
}

void Expander::OnUnloaded(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    // Unloaded is delivered asynchronously; if the control was reparented in the same tick,
    // it is already back in the live visual tree even before Loaded fires, so do not cancel.
    if (IsInLiveTree())
    {
        return;
    }

    // Cancel any in-flight expand transition when leaving the visual tree so stale
    // pending state cannot fire a late Expanded event on a later template change.
    CancelPendingExpandTransition();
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
    m_unloadedRevoker.revoke();
    m_expandStateChangedRevoker.revoke();
    m_expandStoryboardCompletedRevoker.revoke();
    m_isExpandTransitionPending = false;
    m_isWaitingForExpandStateChanged = false;
    ++m_expandTransitionGeneration;
}

bool Expander::HasActiveVisualTransition(
    winrt::VisualStateGroup const& group,
    std::wstring_view fromStateName,
    std::wstring_view toStateName) const
{
    if (!group)
    {
        return false;
    }

    auto transitions = group.Transitions();
    if (!transitions)
    {
        return false;
    }

    auto equalsIgnoreCase = [](std::wstring_view a, std::wstring_view b)
    {
        return a.size() == b.size() && _wcsnicmp(a.data(), b.data(), a.size()) == 0;
    };

    auto groupHasState = [&group](std::wstring_view name)
    {
        if (auto states = group.States())
        {
            for (auto const& state : states)
            {
                if (state.Name() == name)
                {
                    return true;
                }
            }
        }
        return false;
    };

    // Mirror CVisualStateManager::GetTransition scoring:
    // From match = +1, To match = +2 (case-insensitive); only disqualify non-matching
    // names that actually exist in the group, and fall back to the default transition.
    winrt::VisualTransition defaultTransition{ nullptr };
    winrt::VisualTransition bestTransition{ nullptr };
    int bestScore = -1;

    for (auto const& transition : transitions)
    {
        auto const from = transition.From();
        auto const to = transition.To();
        if (from.empty() && to.empty())
        {
            defaultTransition = transition;
            continue;
        }

        int score = -1;
        bool shouldSkip = false;
        if (equalsIgnoreCase(from, fromStateName))
        {
            score += 1;
        }
        else if (!from.empty())
        {
            shouldSkip = groupHasState(from);
        }

        if (equalsIgnoreCase(to, toStateName))
        {
            score += 2;
        }
        else if (!to.empty())
        {
            shouldSkip = shouldSkip || groupHasState(to);
        }

        if (!shouldSkip && score > bestScore)
        {
            bestScore = score;
            bestTransition = transition;
        }
    }

    auto selected = bestTransition ? bestTransition : defaultTransition;
    if (!selected)
    {
        return false;
    }

    if (auto sb = selected.Storyboard())
    {
        if (sb.GetCurrentState() == winrt::ClockState::Active)
        {
            return true;
        }
    }

    auto const duration = selected.GeneratedDuration();
    return duration.Type == winrt::DurationType::TimeSpan && duration.TimeSpan.count() > 0;
}

std::pair<winrt::VisualStateGroup, winrt::VisualState> Expander::GetExpandVisualState(std::wstring_view stateName)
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
                                    return { group, state };
                                }
                            }
                        }
                        return { group, nullptr };
                    }
                }
            }
        }
    }
    return { nullptr, nullptr };
}

void Expander::CompleteExpandStateReached(
    winrt::VisualState const& targetState,
    uint64_t expectedGeneration,
    bool allowAnimation)
{
    if (!m_isExpandTransitionPending || m_expandTransitionGeneration != expectedGeneration)
    {
        return;
    }

    auto expandStoryboard = targetState ? targetState.Storyboard() : nullptr;
    if (expandStoryboard && expandStoryboard.GetCurrentState() == winrt::ClockState::Active)
    {
        if (!allowAnimation)
        {
            // GoToState(..., false) skips VisualTransitions but still starts a state's Storyboard.
            // Snap the storyboard to its final frame so content is at its final position before raising Expanded.
            expandStoryboard.SkipToFill();
            CancelPendingExpandTransition();
            if (IsExpanded())
            {
                RaiseExpandedEvent(*this);
            }
            return;
        }

        m_expandStoryboardCompletedRevoker = expandStoryboard.Completed(
            winrt::auto_revoke,
            [weakThis = winrt::make_weak(static_cast<winrt::Expander>(*this)), expectedGeneration](auto const&, auto const&)
            {
                if (auto strongThis = weakThis.get())
                {
                    auto expander = winrt::get_self<Expander>(strongThis);
                    if (expander->m_isExpandTransitionPending &&
                        expander->m_expandTransitionGeneration == expectedGeneration)
                    {
                        expander->CancelPendingExpandTransition();
                        if (expander->IsExpanded())
                        {
                            expander->RaiseExpandedEvent(strongThis);
                        }
                    }
                }
            });

        if (m_isExpandTransitionPending &&
            m_expandTransitionGeneration == expectedGeneration &&
            expandStoryboard.GetCurrentState() != winrt::ClockState::Active)
        {
            CancelPendingExpandTransition();
            if (IsExpanded())
            {
                RaiseExpandedEvent(*this);
            }
        }
        return;
    }

    CancelPendingExpandTransition();
    if (IsExpanded())
    {
        RaiseExpandedEvent(*this);
    }
}

void Expander::OnIsExpandedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& /*args*/)
{
    const auto isExpanded = IsExpanded();
    const uint64_t propertyChangeGeneration = ++m_isExpandedPropertyChangedGeneration;

    if (isExpanded)
    {
        RaiseExpandingEvent(*this);

        // If an Expanding handler toggled IsExpanded (e.g. false, or false then true),
        // the nested property change already owns the latest state and events.
        if (m_isExpandedPropertyChangedGeneration != propertyChangeGeneration || !IsExpanded())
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

    const std::wstring_view previousStateName = m_lastExpandStateName;
    const std::wstring_view stateBeforePrevious = m_stateBeforeLastExpandState;
    m_stateBeforeLastExpandState = previousStateName;
    m_lastExpandStateName = stateName;

    // Gate VSM inspection and Unloaded subscription on having Expanded subscribers so
    // deferred VSM optimization is preserved when no handler is attached (including stable builds).
    // Check IsInLiveTree() rather than IsLoaded() alone because IsLoaded stays false while Loaded is queued.
    const bool trackExpandedCompletion = isExpanded && raiseExpandedWhenCompleted && static_cast<bool>(m_expandedEventSource);
    const bool canAwaitTransition = trackExpandedCompletion && IsInLiveTree();

    winrt::VisualStateGroup expandStatesGroup{ nullptr };
    winrt::VisualState targetState{ nullptr };
    winrt::hstring sourceStateName{ previousStateName };
    const uint64_t expectedGeneration = m_expandTransitionGeneration;

    if (canAwaitTransition)
    {
        std::tie(expandStatesGroup, targetState) = GetExpandVisualState(stateName);
        if (expandStatesGroup && targetState)
        {
            // Reconcile the source state with ExpandStates.CurrentState in case a custom template
            // moved the group to an additional state before expansion. Preserve previousStateName
            // only when VSM is mid-transition from stateBeforePrevious -> previousStateName.
            if (auto currentState = expandStatesGroup.CurrentState())
            {
                auto currentStateName = currentState.Name();
                const bool isPreviousTransitionInFlight =
                    !previousStateName.empty() &&
                    currentStateName != previousStateName &&
                    currentStateName == stateBeforePrevious;
                if (!isPreviousTransitionInFlight)
                {
                    sourceStateName = currentStateName;
                }
            }

            m_isExpandTransitionPending = true;
            m_isWaitingForExpandStateChanged = true;
            m_unloadedRevoker = Unloaded(winrt::auto_revoke, { this, &Expander::OnUnloaded });
            const winrt::hstring targetStateName{ stateName };

            m_expandStateChangedRevoker = expandStatesGroup.CurrentStateChanged(
                winrt::auto_revoke,
                [weakThis = winrt::make_weak(static_cast<winrt::Expander>(*this)),
                 targetState,
                 targetStateName,
                 expectedGeneration,
                 useTransitions](auto const&, winrt::VisualStateChangedEventArgs const& args)
                {
                    if (auto strongThis = weakThis.get())
                    {
                        auto expander = winrt::get_self<Expander>(strongThis);
                        if (expander->m_isExpandTransitionPending &&
                            expander->m_isWaitingForExpandStateChanged &&
                            expander->m_expandTransitionGeneration == expectedGeneration)
                        {
                            auto newState = args.NewState();
                            if (newState && newState.Name() == targetStateName)
                            {
                                expander->m_isWaitingForExpandStateChanged = false;
                                expander->m_expandStateChangedRevoker.revoke();
                                expander->CompleteExpandStateReached(targetState, expectedGeneration, useTransitions);
                            }
                        }
                    }
                });
        }
    }

    const bool goToStateSucceeded = winrt::VisualStateManager::GoToState(*this, stateName, useTransitions);

    // A custom VisualStateManager may re-entrantly toggle IsExpanded during GoToState;
    // the nested UpdateExpandState already owns the latest state and events.
    if (m_expandTransitionGeneration != expectedGeneration)
    {
        return;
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

    if (trackExpandedCompletion)
    {
        if (!canAwaitTransition || !expandStatesGroup || !targetState || !goToStateSucceeded)
        {
            CancelPendingExpandTransition();
            if (IsExpanded())
            {
                RaiseExpandedEvent(*this);
            }
        }
        else if (m_isExpandTransitionPending &&
                 m_isWaitingForExpandStateChanged &&
                 m_expandTransitionGeneration == expectedGeneration)
        {
            // When useTransitions is true and VSM selected a nonzero VisualTransition
            // (active transition storyboard or nonzero GeneratedDuration), wait for CurrentStateChanged
            // instead of checking CurrentState equality (which may still name stateName from an earlier
            // completed expansion during a collapse-and-reopen reversal).
            if (!useTransitions ||
                sourceStateName == stateName ||
                !HasActiveVisualTransition(expandStatesGroup, sourceStateName, stateName))
            {
                m_isWaitingForExpandStateChanged = false;
                m_expandStateChangedRevoker.revoke();
                CompleteExpandStateReached(targetState, expectedGeneration, useTransitions);
            }
        }
    }
}
