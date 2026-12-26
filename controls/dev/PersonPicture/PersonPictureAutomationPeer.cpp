// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "PersonPicture.h"
#include "PersonPictureAutomationPeer.h"

#include "PersonPictureAutomationPeer.properties.cpp"

PersonPictureAutomationPeer::PersonPictureAutomationPeer(winrt::PersonPicture const& owner) :
    ReferenceTracker(owner)
{
}

//IAutomationPeerOverrides

winrt::AutomationControlType PersonPictureAutomationPeer::GetAutomationControlTypeCore()
{
    return winrt::AutomationControlType::Text;
}

winrt::hstring PersonPictureAutomationPeer::GetClassNameCore()
{
    return winrt::hstring_name_of<winrt::PersonPicture>();
}

winrt::hstring PersonPictureAutomationPeer::GetNameCore()
{
    const auto personPicture = winrt::get_self<PersonPicture>(Owner().as<winrt::PersonPicture>())->get_strong();
    winrt::hstring name;

    // A label can lead back here, for example when the picture and the text next to it are the label of each other. Then the
    // built-in name below ends the circle.
    if (!m_isGettingName)
    {
        m_isGettingName = true;
        const auto scopeGuard = gsl::finally([this]() { m_isGettingName = false; });

        // The control's own text in the property is no name from the app. So a label goes first, also one that came later.
        const auto labeledBy = personPicture->HasDefaultAutomationName() ? GetLabeledBy() : nullptr;
        name = labeledBy ? labeledBy.GetName() : __super::GetNameCore();
    }

    // The app can name the picture with a binding or a label that has no text yet, or take its name away.
    return name.empty() ? personPicture->GetDefaultAutomationName() : name;
}
