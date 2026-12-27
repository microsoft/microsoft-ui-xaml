// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "InkToolbarRulerButton.g.h"
#include "InkToolbarRulerButton.properties.h"

#include "InkToolbarToggleButton.h"
#include "ResourceAccessor.h"

// Dedicated ruler toggle button (WUXC parity: Windows.UI.Xaml.Controls.InkToolbarRulerButton).
// Structurally an InkToolbarToggleButton whose ToggleKind is Ruler, so GetToggleButton(Ruler)
// returns a strongly-typed InkToolbarRulerButton and apps can add one to InkToolbar.Children.
class InkToolbarRulerButton :
    public winrt::implementation::InkToolbarRulerButtonT<InkToolbarRulerButton, InkToolbarToggleButton>,
    public InkToolbarRulerButtonProperties
{
public:
    ForwardRefToBaseReferenceTracker(InkToolbarToggleButton)

    InkToolbarRulerButton()
    {
        SetToggleKind(winrt::InkToolbarToggle::Ruler);
        SetDefaultStyleKey(this);
    }

    // Disambiguate from InkToolbarToggleButton. Ruler (UWP parity) is set by InkToolbar when the ruler is shown.
    using InkToolbarRulerButtonProperties::EnsureProperties;
    using InkToolbarRulerButtonProperties::ClearProperties;

    // UWP InkToolbarRulerButton::GetLocalizedToggleName: tooltip and automation name for the toggle.
    winrt::hstring GetLocalizedToggleName() override
    {
        try
        {
            return ResourceAccessor::GetLocalizedStringResource(SR_InkToolbarStencilRulerName);
        }
        catch (winrt::hresult_error const&)
        {
            return {};
        }
    }
};
