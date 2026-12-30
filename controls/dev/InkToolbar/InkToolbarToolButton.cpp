// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// Faithful C++/WinRT port of onecoreuap\...\inkcontrols\lib\InkToolbarToolButton_Partial.cpp.
// Logic preserved 1:1; OS-dxaml scaffolding (composable RadioButton factory dance,
// QueryInterfaceOverride, RS1 CQuirksMode2 quirk, HRESULT/boxing) dropped because the lift
// generated base composes RadioButton and *this is the Control.

#include "pch.h"
#include "common.h"
#include "InkToolbarToolButton.h"
#include "InkToolbarToolButtonAutomationPeer.h"
#include "InkToolbar.h"
#include "InkToolbarEraserButton.h"
#include "InkToolbarCustomToolButton.h"
#include "InkToolbarCustomPenButton.h"
#include "InkToolbarFlyoutHelper.h"
#include "InkToolbarTrace.h"

InkToolbarToolButton::InkToolbarToolButton()
{
    // UWP InitializeImpl: create an attached Flyout for this tool's L3 (pen/eraser/stencil config),
    // let it escape XamlIsland bounds, and apply InkToolbarFlyoutStyle if present. RS1 apps kept the
    // AttachedFlyout from generic.xaml; the lift always builds it in code (single generic.xaml style
    // instance would otherwise be shared across all buttons of a type). Done in the ctor here since
    // the RadioButton base is already composed.
    auto flyout = winrt::Flyout{};
    flyout.ShouldConstrainToRootBounds(false);

    // The keyed InkToolbarFlyoutStyle in generic.xaml is not reachable from the button's resources, so
    // apply the equivalent (zero-padding) presenter style in code to match WinUI 2 flyout padding.
    ApplyInkToolbarFlyoutStyle(flyout);

    winrt::FlyoutBase::SetAttachedFlyout(*this, flyout);
}

void InkToolbarToolButton::OnApplyTemplate()
{
    // Push initial visual states now that the template parts (extension glyph, etc.) exist.
    UpdateStates(false);

    // UWP OnApplyTemplateImpl: set the tooltip from the leaf's localized tool name. UWP also wrote it into
    // AutomationProperties.Name, over a name from the app. Here the automation peer gives it when the app gives none.
    // UWP used the non-throwing LOG_IF_FAILED; guard the resource lookup so a failure to load the
    // localized string degrades gracefully (empty name) instead of propagating out of OnApplyTemplate.
    winrt::hstring localizedToolName;
    try
    {
        localizedToolName = GetLocalizedToolName();
    }
    catch (winrt::hresult_error const& e)
    {
        InkToolbarLogHResult(e.code(), L"tool button name lookup");
    }
    if (!localizedToolName.empty())
    {
        winrt::ToolTipService::SetToolTip(*this, winrt::box_value(localizedToolName));
    }

    // UWP InkToolbarToolButton also names the attached flyout; without it Narrator announces the
    // flyout as "popup". Guarded like the tool name above.
    winrt::hstring flyoutName;
    try
    {
        flyoutName = GetFlyoutName();
    }
    catch (winrt::hresult_error const& e)
    {
        InkToolbarLogHResult(e.code(), L"tool button flyout name lookup");
    }
    if (!flyoutName.empty())
    {
        if (auto flyout = winrt::FlyoutBase::GetAttachedFlyout(*this))
        {
            winrt::AutomationProperties::SetName(flyout, flyoutName);
            // A tool's options flyout is not a dialog; as one, Narrator reads its whole content on open.
            winrt::AutomationProperties::SetIsDialog(flyout, false);
        }
    }

    // Run derived-class template work (pen palette, eraser flyout, etc.). See OnApplyTemplateCore.
    OnApplyTemplateCore();
}

winrt::AutomationPeer InkToolbarToolButton::OnCreateAutomationPeer()
{
    return winrt::make<InkToolbarToolButtonAutomationPeer>(*this);
}

void InkToolbarToolButton::OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    // UWP: only IsExtensionGlyphShown drives a state change here.
    if (args.Property() == winrt::InkToolbarToolButton::IsExtensionGlyphShownProperty())
    {
        UpdateStates(true);
    }
}

void InkToolbarToolButton::SetButtonDirection(winrt::InkToolbarButtonFlyoutPlacement direction)
{
    m_direction = direction;
    UpdateStates(false);
}

// UWP UpdateStates: extension-glyph visibility state, RTL/LTR state, and flyout-direction state.
void InkToolbarToolButton::UpdateStates(bool useTransitions)
{
    const bool isExtensionGlyphShown = IsExtensionGlyphShown();
    winrt::VisualStateManager::GoToState(
        *this, isExtensionGlyphShown ? L"ShowExtensionGlyph" : L"HideExtensionGlyph", useTransitions);

    const bool isRtl = FlowDirection() == winrt::FlowDirection::RightToLeft;
    winrt::VisualStateManager::GoToState(*this, isRtl ? L"RightToLeft" : L"LeftToRight", useTransitions);

    winrt::hstring directionState;
    switch (m_direction)
    {
    case winrt::InkToolbarButtonFlyoutPlacement::Auto:
    case winrt::InkToolbarButtonFlyoutPlacement::Bottom:
        directionState = L"BottomDirection";
        break;
    case winrt::InkToolbarButtonFlyoutPlacement::Top:
        directionState = L"TopDirection";
        break;
    case winrt::InkToolbarButtonFlyoutPlacement::Left:
        directionState = isRtl ? L"RightDirection" : L"LeftDirection";
        break;
    case winrt::InkToolbarButtonFlyoutPlacement::Right:
        directionState = isRtl ? L"LeftDirection" : L"RightDirection";
        break;
    default:
        directionState = L"BottomDirection";
        break;
    }
    winrt::VisualStateManager::GoToState(*this, directionState, useTransitions);
}

void InkToolbarToolButton::SetParentInkToolbar(winrt::InkToolbar const& inkToolbar)
{
    m_parentInkToolbar = winrt::make_weak(inkToolbar);
}

winrt::InkToolbar InkToolbarToolButton::GetParentInkToolbar()
{
    return m_parentInkToolbar.get();
}

// L3 = the tool's config flyout (the attached Flyout created above / assigned by the pen buttons).
// True when this tool opens a dropdown: the eraser only when it has items to show, custom tools/pens only
// when they supply configuration content, and the built-in pens always. Matches the extension-glyph rule.
bool InkToolbarToolButton::HasL3()
{
    if (!winrt::FlyoutBase::GetAttachedFlyout(*this))
    {
        return false;
    }
    // ToolKind is set by each concrete button's constructor, so it identifies the concrete type. (A
    // try_as on this implementation would query the composed XAML base, not the derived interfaces.)
    switch (ToolKind())
    {
    case winrt::InkToolbarTool::Eraser:
        return static_cast<InkToolbarEraserButton*>(this)->ShouldShowL3();
    case winrt::InkToolbarTool::CustomTool:
        return static_cast<InkToolbarCustomToolButton*>(this)->ConfigurationContent() != nullptr;
    case winrt::InkToolbarTool::CustomPen:
        return static_cast<InkToolbarCustomPenButton*>(this)->ConfigurationContent() != nullptr;
    default:
        return true;
    }
}

bool InkToolbarToolButton::IsL3Open()
{
    if (auto toolbar = GetParentInkToolbar())
    {
        return winrt::get_self<InkToolbar>(toolbar)->IsL3Open(*this);
    }
    return false;
}

void InkToolbarToolButton::OpenL3()
{
    // Route through the toolbar: it builds the L3 content (pen config / eraser items), applies the
    // flyout placement and registers the open flyout. ShowAttachedFlyout alone would show an empty one.
    if (auto toolbar = GetParentInkToolbar())
    {
        winrt::get_self<InkToolbar>(toolbar)->OpenL3(*this);
        return;
    }
    winrt::FlyoutBase::ShowAttachedFlyout(*this);
}

void InkToolbarToolButton::CloseL3()
{
    if (auto toolbar = GetParentInkToolbar())
    {
        winrt::get_self<InkToolbar>(toolbar)->CloseL3(*this);
        return;
    }
    if (auto flyout = winrt::FlyoutBase::GetAttachedFlyout(*this))
    {
        flyout.Hide();
    }
}
