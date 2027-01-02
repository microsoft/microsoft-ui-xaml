// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ResourceAccessor.h"
#include "NavigationViewAutomationPeer.h"
#include "NavigationView.h"
#include "NavigationViewItemBase.h"
#include "SharedHelpers.h"
#include "NavigationViewAutomationPeer.properties.cpp"


NavigationViewAutomationPeer::NavigationViewAutomationPeer(winrt::NavigationView const& owner) :
    ReferenceTracker(owner)
{
}

winrt::AutomationControlType NavigationViewAutomationPeer::GetAutomationControlTypeCore()
{
    // It holds the menu and the page, so a role for the menu alone would be wrong.
    return winrt::AutomationControlType::Pane;
}

winrt::IInspectable NavigationViewAutomationPeer::GetPatternCore(winrt::PatternInterface const& patternInterface)
{
    if (patternInterface == winrt::PatternInterface::Selection)
    {
        return *this;
    }

    return __super::GetPatternCore(patternInterface);
}

winrt::hstring NavigationViewAutomationPeer::GetClassNameCore()
{
    return winrt::hstring_name_of<winrt::NavigationView>();
}

bool NavigationViewAutomationPeer::CanSelectMultiple()
{
    return false;
}

bool NavigationViewAutomationPeer::IsSelectionRequired()
{
    return false;
}

winrt::com_array<winrt::Microsoft::UI::Xaml::Automation::Provider::IRawElementProviderSimple> NavigationViewAutomationPeer::GetSelection()
{
    if (auto nv = Owner().try_as<winrt::NavigationView>())
    {
        if (auto nvi = winrt::get_self<NavigationView>(nv)->GetSelectedContainer())
        {
            if (auto peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(nvi))
            {
                return { ProviderFromPeer(peer) };
            }
        }
    }
    return {};
}

void NavigationViewAutomationPeer::RaiseSelectionChangedEvent(winrt::IInspectable const& oldSelection, winrt::IInspectable const& newSelection)
{
    if (winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::SelectionItemPatternOnElementSelected))
    {
        if (auto nv = Owner().try_as<winrt::NavigationView>())
        {
            if (auto nvi = winrt::get_self<NavigationView>(nv)->GetSelectedContainer())
            {
                if (auto peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(nvi))
                {
                    peer.RaiseAutomationEvent(winrt::AutomationEvents::SelectionItemPatternOnElementSelected);
                }
            }
        }
    }
}
