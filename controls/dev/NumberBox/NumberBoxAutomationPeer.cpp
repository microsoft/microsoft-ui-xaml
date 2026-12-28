// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ResourceAccessor.h"
#include "NumberBox.h"
#include "NumberBoxAutomationPeer.h"
#include "Utils.h"

#include "NumberBoxAutomationPeer.properties.cpp"

NumberBoxAutomationPeer::NumberBoxAutomationPeer(winrt::NumberBox const& owner)
    : ReferenceTracker(owner)
{
}

// IAutomationPeerOverrides
winrt::IInspectable NumberBoxAutomationPeer::GetPatternCore(winrt::PatternInterface const& patternInterface)
{
    if (patternInterface == winrt::PatternInterface::RangeValue)
    {
        return *this;
    }

    return __super::GetPatternCore(patternInterface);
}

hstring NumberBoxAutomationPeer::GetClassNameCore()
{
    return winrt::hstring_name_of<winrt::NumberBox>();
}

hstring NumberBoxAutomationPeer::GetNameCore()
{
    winrt::hstring name = __super::GetNameCore();

    // A header can have the NumberBox as its own LabeledBy, which leads back here.
    if (name.empty() && !m_isGettingHeaderName)
    {
        if (auto numberBox = Owner().try_as<winrt::NumberBox>())
        {
            const auto header = numberBox.Header();
            if (const auto headerElement = header.try_as<winrt::UIElement>())
            {
                auto scopeGuard = gsl::finally([this]() { m_isGettingHeaderName = false; });
                m_isGettingHeaderName = true;

                // Ask the peer, as the framework does for the LabeledBy of the text box.
                if (const auto headerPeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(headerElement))
                {
                    name = headerPeer.GetName();
                }
            }
            else
            {
                name = SharedHelpers::TryGetStringRepresentationFromObject(header);
            }
        }
    }

    return name;
}

winrt::AutomationControlType NumberBoxAutomationPeer::GetAutomationControlTypeCore()
{
    return winrt::AutomationControlType::Spinner;
}

com_ptr<NumberBox> NumberBoxAutomationPeer::GetImpl()
{
    com_ptr<NumberBox> impl = nullptr;

    if (auto numberBox = Owner().try_as<winrt::NumberBox>())
    {
        impl = winrt::get_self<NumberBox>(numberBox)->get_strong();
    }

    return impl;
}

// IRangeValueProvider
double NumberBoxAutomationPeer::Minimum()
{
    return GetImpl()->Minimum();
}

double NumberBoxAutomationPeer::Maximum()
{
    return GetImpl()->Maximum();
}

double NumberBoxAutomationPeer::Value()
{
    return GetImpl()->Value();
}

double NumberBoxAutomationPeer::SmallChange()
{
    return GetImpl()->SmallChange();
}

double NumberBoxAutomationPeer::LargeChange()
{
    return GetImpl()->LargeChange();
}

void NumberBoxAutomationPeer::SetValue(double value)
{
    GetImpl()->Value(value);
}

void NumberBoxAutomationPeer::RaiseValueChangedEvent(double oldValue, double newValue)
{
    __super::RaisePropertyChangedEvent(winrt::RangeValuePatternIdentifiers::ValueProperty(),
        winrt::PropertyValue::CreateDouble(oldValue),
        winrt::PropertyValue::CreateDouble(newValue));
}
