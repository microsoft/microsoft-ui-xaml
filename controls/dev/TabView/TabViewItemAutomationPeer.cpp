// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ResourceAccessor.h"
#include "TabViewItem.h"
#include "TabViewItemAutomationPeer.h"
#include "Utils.h"
#include "SharedHelpers.h"

#include "TabViewItemAutomationPeer.properties.cpp"

TabViewItemAutomationPeer::TabViewItemAutomationPeer(winrt::TabViewItem const& owner)
    : ReferenceTracker(owner)
{
}

// IAutomationPeerOverrides
winrt::IInspectable TabViewItemAutomationPeer::GetPatternCore(winrt::PatternInterface const& patternInterface)
{
    // We subclass from ListViewItemAutomationPeer without using everything from it,
    // so we need to make sure we are returning TabViewItem's AutomationPeer for selection and drag, and not the parent class version
    if (patternInterface == winrt::PatternInterface::SelectionItem || patternInterface == winrt::PatternInterface::Drag)
    {
        return *this;
    }
    return __super::GetPatternCore(patternInterface);
}

hstring TabViewItemAutomationPeer::GetClassNameCore()
{
    return winrt::hstring_name_of<winrt::TabViewItem>();
}

winrt::AutomationControlType TabViewItemAutomationPeer::GetAutomationControlTypeCore()
{
    return winrt::AutomationControlType::TabItem;
}

// Only a text that is certain. The string representation of any other header is often just the name of its class, so
// GetNameCore asks for it last, after the content.
static winrt::hstring GetHeaderText(winrt::IInspectable const& header)
{
    if (const auto headerElement = header.try_as<winrt::UIElement>())
    {
        if (const auto name = winrt::AutomationProperties::GetName(headerElement); !name.empty())
        {
            return name;
        }

        const auto textBlock = headerElement.try_as<winrt::TextBlock>();
        return textBlock ? textBlock.Text() : winrt::hstring{};
    }

    return winrt::unbox_value_or<winrt::hstring>(header, L"");
}

winrt::hstring TabViewItemAutomationPeer::GetNameCore()
{
    if (const auto tvi = Owner().try_as<winrt::TabViewItem>())
    {
        if (const auto name = winrt::AutomationProperties::GetName(tvi); !name.empty())
        {
            return name;
        }

        // The base class would take the text of the content before the header.
        if (const auto headerText = GetHeaderText(tvi.Header()); !headerText.empty())
        {
            const auto label = GetLabeledBy();
            const auto labelName = label ? label.GetName() : winrt::hstring{};
            return labelName.empty() ? headerText : labelName;
        }
    }

    winrt::hstring returnHString = __super::GetNameCore();

    // If a name hasn't been provided by AutomationProperties.Name in markup:
    if (returnHString.empty())
    {
        if (auto tvi = Owner().try_as<winrt::TabViewItem>())
        {
            returnHString = SharedHelpers::TryGetStringRepresentationFromObject(tvi.Header());
        }
    }

    return returnHString;
}


bool TabViewItemAutomationPeer::IsSelected()
{
    if (auto tvi = TryGetImplementation<TabViewItem>(Owner()))
    {
        return tvi->IsSelected();
    }
    return false;
}

winrt::IRawElementProviderSimple TabViewItemAutomationPeer::SelectionContainer()
{
    if (const auto parent = GetParentTabView())
    {
        if (const auto peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(parent))
        {
            return ProviderFromPeer(peer);
        }
    }
    return nullptr;
}

void TabViewItemAutomationPeer::AddToSelection()
{
    Select();
}

void TabViewItemAutomationPeer::RemoveFromSelection()
{
    // Can't unselect in a TabView without knowing next selection
}

void TabViewItemAutomationPeer::Select()
{
    if (auto owner = TryGetImplementation<TabViewItem>(Owner()))
    {
        owner->IsSelected(true);
    }
}

winrt::TabView TabViewItemAutomationPeer::GetParentTabView()
{
    winrt::TabView parentTabView{ nullptr };

    winrt::TabViewItem tabViewItem = Owner().try_as<winrt::TabViewItem>();
    if (tabViewItem)
    {
        parentTabView = winrt::get_self<TabViewItem>(tabViewItem)->GetParentTabView();
    }
    return parentTabView;
}
