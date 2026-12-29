// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TitleBar.h"
#include "TitleBarTemplateSettings.h"
#include "TitleBarAutomationPeer.h"
#include "ResourceAccessor.h"
#include "TypeLogging.h"
#include "RuntimeProfiler.h"
#include <cmath>

// Not in CppWinRTIncludes.h: Microsoft.UI.h's WindowId conflicts with Microsoft.UI.Content.h's.
#include <winrt\Microsoft.UI.Interop.h>

bool TitleBarTrace::s_IsDebugOutputEnabled{ false };
bool TitleBarTrace::s_IsVerboseDebugOutputEnabled{ false };

TitleBar::TitleBar()
{
    TITLEBAR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);

    __RP_Marker_ClassById(RuntimeProfiler::ProfId_TitleBar);

    SetValue(s_TemplateSettingsProperty, winrt::make<::TitleBarTemplateSettings>());

    SetDefaultStyleKey(this);

    m_sizeChangedRevoker = SizeChanged(winrt::auto_revoke, { this, &TitleBar::OnSizeChanged });
    m_loadedRevoker = Loaded(winrt::auto_revoke, { this, &TitleBar::OnLoaded });
    m_flowDirectionChangedRevoker = RegisterPropertyChanged(*this, winrt::FrameworkElement::FlowDirectionProperty(), { this, &TitleBar::OnFlowDirectionChanged });
}

TitleBar::~TitleBar()
{
    TITLEBAR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);

    m_sizeChangedRevoker.revoke();
    m_loadedRevoker.revoke();
    m_xamlRootChangedRevoker.revoke();
    m_flowDirectionChangedRevoker.revoke();

    if (m_inputActivationChangedToken.value)
    {
        m_inputActivationListener.InputActivationChanged(m_inputActivationChangedToken);
        m_inputActivationChangedToken.value = 0;
    }

    UnregisterRegionsChanged();

    const auto appWindow = TryGetAppWindow();
    if (appWindow)
    {
        // Safely restore default if the window title still matches what we last applied
        ResetTitle(Title());
    }
}

winrt::AutomationPeer TitleBar::OnCreateAutomationPeer()
{
    return winrt::make<TitleBarAutomationPeer>(*this);
}

void TitleBar::OnApplyTemplate()
{
    TITLEBAR_TRACE_INFO(*this, TRACE_MSG_METH, METH_NAME, this);

    __super::OnApplyTemplate();

    winrt::IControlProtected controlProtected{ *this };

    m_leftPaddingColumn.set(GetTemplateChildT<winrt::ColumnDefinition>(s_leftPaddingColumnName, controlProtected));
    m_rightPaddingColumn.set(GetTemplateChildT<winrt::ColumnDefinition>(s_rightPaddingColumnName, controlProtected));

    auto appWindowId = GetAppWindowId();

    if (appWindowId.Value != 0)
    {
        m_inputActivationListener = winrt::Microsoft::UI::Input::InputActivationListener::GetForWindowId(appWindowId);
        m_inputActivationChangedToken = m_inputActivationListener.InputActivationChanged({ this, &TitleBar::OnInputActivationChanged });
    }

    UpdateHeight();
    UpdatePadding();
    UpdateIcon();
    UpdateBackButton();
    UpdatePaneToggleButton();
    UpdateTitle();
    UpdateSubtitle();
    UpdateLeftHeader();
    UpdateContent();
    UpdateRightHeader();
    UpdateInteractableElementsList();
    UpdateDragRegion();
    UpdateIconRegion();
}

void TitleBar::HandleTitleChange(const winrt::hstring& oldTitle, const winrt::hstring& newTitle)
{
    // If transitioning from non-empty to empty, prefer ResetTitle to avoid overwriting external titles.
    if (!oldTitle.empty() && newTitle.empty())
    {
        ResetTitle(oldTitle);
        GoToState(s_titleTextCollapsedVisualStateName, false);
    }
    else
    {
        UpdateTitle();
    }
}

void TitleBar::OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    winrt::IDependencyProperty property = args.Property();

    if (property == s_AutoRefreshDragRegionsProperty)
    {
        UpdateAutoRefreshDragRegions();
    }
    else if (property == s_IsBackButtonVisibleProperty)
    {
        UpdateBackButton();
    }
    else if (property == s_IsBackButtonEnabledProperty)
    {
        UpdateInteractableElementsList();
    }
    else if (property == s_IsPaneToggleButtonVisibleProperty)
    {
        UpdatePaneToggleButton();
    }
    else if (property == s_IconSourceProperty)
    {
        UpdateIcon();
    }
    else if (property == s_TitleProperty)
    {
        const auto oldTitle = winrt::unbox_value_or<winrt::hstring>(args.OldValue(), L"");
        const auto newTitle = Title();

        HandleTitleChange(oldTitle, newTitle);
    }
    else if (property == s_SubtitleProperty)
    {
        UpdateSubtitle();
    }
    else if (property == s_LeftHeaderProperty)
    {
        UpdateLeftHeader();
    }
    else if (property == s_ContentProperty)
    {
        UpdateContent();
    }
    else if (property == s_RightHeaderProperty)
    {
        UpdateRightHeader();
    }

    UpdateDragRegion();
    UpdateIconRegion();
}

void TitleBar::GoToState(std::wstring_view const& stateName, bool useTransitions)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH_STR_INT, METH_NAME, this, stateName.data(), useTransitions);

    winrt::VisualStateManager::GoToState(*this, stateName, useTransitions);
}

void TitleBar::OnSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (Content() != nullptr)
    {
        const auto contentArea = m_contentArea.get();
        const auto contentAreaGrid = m_contentAreaGrid.get();

        if (contentArea && contentAreaGrid)
        {
            if (!m_compactModeThresholdWidth && contentArea.DesiredSize().Width >= contentAreaGrid.ActualWidth())
            {
                m_compactModeThresholdWidth = args.NewSize().Width;
                m_isCompact = true;
                GoToState(s_compactVisualStateName, false);
            }
            else if (m_isCompact && args.NewSize().Width >= m_compactModeThresholdWidth)
            {
                m_compactModeThresholdWidth = 0.0;
                m_isCompact = false;
                GoToState(s_expandedVisualStateName, false);
                UpdateTitle();
                UpdateSubtitle();
            }
        }
    }

    UpdateDragRegion();
    UpdateIconRegion();
}

void TitleBar::OnLoaded(const winrt::IInspectable& /*sender*/, const winrt::RoutedEventArgs& /*args*/)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    // Loaded is raised again when the TitleBar moves to another XamlRoot. Assigning the revoker drops the
    // subscription to the previous one.
    if (const auto xamlRoot = XamlRoot())
    {
        // XamlRoot can outlive the TitleBar and may already be raising Changed while the TitleBar is destroyed, so don't
        // capture a raw this. As elsewhere, use make_weak instead of get_weak, which can over-release a composed object.
        const auto weakThis = winrt::make_weak(static_cast<winrt::TitleBar>(*this));
        m_xamlRootChangedRevoker = xamlRoot.Changed(winrt::auto_revoke,
            [weakThis](const winrt::XamlRoot& sender, const winrt::XamlRootChangedEventArgs& args)
            {
                if (const auto strongThis = weakThis.get())
                {
                    winrt::get_self<TitleBar>(strongThis)->OnXamlRootChanged(sender, args);
                }
            });
    }
    else
    {
        m_xamlRootChangedRevoker.revoke();
    }

    UpdatePadding();

    // New padding moves the headers after SizeChanged has updated their clickable regions, and the TitleBar can be in
    // another window now.
    UpdateRegionsAfterLayout();

    // Another TitleBar can have set the regions of the window since this one was unloaded. Don't do this the first time, so
    // that a TitleBar without buttons doesn't clear regions that the app has set.
    m_forceDragRegionUpdate = m_hasBeenLoaded;
    m_hasBeenLoaded = true;

    const auto weakThis = winrt::make_weak(static_cast<winrt::TitleBar>(*this));
    m_layoutUpdatedRevoker = LayoutUpdated(winrt::auto_revoke,
        [weakThis](const winrt::IInspectable&, const winrt::IInspectable&)
        {
            if (const auto strongThis = weakThis.get())
            {
                winrt::get_self<TitleBar>(strongThis)->OnLayoutUpdated();
            }
        });
}

void TitleBar::OnXamlRootChanged(const winrt::XamlRoot& /*sender*/, const winrt::XamlRootChangedEventArgs& /*args*/)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    // The caption insets are in physical pixels, so the padding columns depend on RasterizationScale. A TitleBar can
    // keep its size in DIPs through a scale change, so SizeChanged isn't enough to refresh them.
    UpdatePadding();

    // New padding moves the headers, and the regions are in physical pixels, so they depend on RasterizationScale too.
    // Without a SizeChanged nothing else updates them.
    UpdateRegionsAfterLayout();
}

// Updates the clickable and icon regions once the elements are in their new places.
void TitleBar::UpdateRegionsAfterLayout()
{
    m_updateRegionsAfterLayout = true;

    // The padding may not have changed, so make sure that there is a layout pass.
    InvalidateArrange();
}

// Raised after every layout pass while the TitleBar is loaded.
void TitleBar::OnLayoutUpdated()
{
    if (!IsLoaded())
    {
        // OnLoaded subscribes again. This releases the calling lambda, so it has to come last.
        m_layoutUpdatedRevoker.revoke();
    }
    else if (!IsVisibleInTree())
    {
        // Another TitleBar can set the regions of the window in the meantime. There is no event for an ancestor being
        // collapsed, so this is where it's noticed.
        m_updateRegionsAfterLayout = true;
        m_forceDragRegionUpdate = true;
    }
    else if (m_updateRegionsAfterLayout)
    {
        m_updateRegionsAfterLayout = false;
        UpdateDragRegion();
        UpdateIconRegion();
    }
}

// The regions belong to the window, so a TitleBar that was removed (it can stay in memory) or collapsed must not overwrite
// the ones of the TitleBar that is shown instead. OnLayoutUpdated updates the regions once it's shown.
bool TitleBar::CanUpdateRegions()
{
    if (IsLoaded() && IsVisibleInTree())
    {
        // If the window was mirrored since the last update, this asks for new padding first. The regions have to wait for
        // it, or a header that is still in its old place gets a region on top of the caption buttons.
        return !UpdateIfWindowMirroringChanged();
    }

    m_updateRegionsAfterLayout = true;
    return false;
}

// Mirroring a window moves its caption buttons to the other side, but doesn't change the size or the layout of the TitleBar.
// Returns true if that happened since the last UpdatePadding. The regions are then updated after the next layout pass.
bool TitleBar::UpdateIfWindowMirroringChanged()
{
    if (IsWindowMirrored() == m_isPaddingForMirroredWindow)
    {
        return false;
    }

    UpdatePadding();
    UpdateRegionsAfterLayout();
    return true;
}

void TitleBar::UnregisterRegionsChanged()
{
    if (m_inputNonClientPointerSource && m_regionsChangedToken.value)
    {
        m_inputNonClientPointerSource.RegionsChanged(m_regionsChangedToken);
    }
    m_regionsChangedToken.value = 0;
}

// True if neither the TitleBar nor any of its ancestors is collapsed.
bool TitleBar::IsVisibleInTree()
{
    winrt::DependencyObject current = static_cast<winrt::TitleBar>(*this);
    while (current)
    {
        const auto element = current.try_as<winrt::UIElement>();
        if (element && element.Visibility() == winrt::Visibility::Collapsed)
        {
            return false;
        }
        current = winrt::VisualTreeHelper::GetParent(current);
    }

    return true;
}

void TitleBar::OnFlowDirectionChanged(const winrt::DependencyObject& /*sender*/, const winrt::DependencyProperty& /*args*/)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    UpdatePadding();

    // The buttons and headers move to the other side while the TitleBar keeps its size.
    UpdateRegionsAfterLayout();
}

void TitleBar::OnInputActivationChanged(const winrt::InputActivationListener& sender, const winrt::InputActivationListenerActivationChangedEventArgs& args)
{
    bool isDeactivated = sender.State() == winrt::InputActivationState::Deactivated;

    TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"isDeactivated:", isDeactivated);

    if (IsBackButtonVisible() && IsBackButtonEnabled())
    {
       GoToState(isDeactivated ? s_backButtonDeactivatedVisualStateName : s_backButtonVisibleVisualStateName, false);
    }

    if (IsPaneToggleButtonVisible())
    {
        GoToState(isDeactivated ? s_paneToggleButtonDeactivatedVisualStateName : s_paneToggleButtonVisibleVisualStateName, false);
    }

    if (IconSource() != nullptr)
    {
       GoToState(isDeactivated ? s_iconDeactivatedVisualStateName : s_iconVisibleVisualStateName, false);
    }

    if (!Title().empty())
    {
        if (!m_isCompact)
        {
            GoToState(isDeactivated ? s_titleTextDeactivatedVisualStateName : s_titleTextVisibleVisualStateName, false);
        }
    }

    if (!Subtitle().empty())
    {
        if (!m_isCompact)
        {
            GoToState(isDeactivated ? s_subtitleTextDeactivatedVisualStateName : s_subtitleTextVisibleVisualStateName, false);
        }
    }

    if (LeftHeader() != nullptr)
    {
        GoToState(isDeactivated ? s_leftHeaderDeactivatedVisualStateName : s_leftHeaderVisibleVisualStateName, false);
    }

    if (Content() != nullptr)
    {
        GoToState(isDeactivated ? s_contentDeactivatedVisualStateName : s_contentVisibleVisualStateName, false);
    }

    if (RightHeader() != nullptr)
    {
        GoToState(isDeactivated ? s_rightHeaderDeactivatedVisualStateName : s_rightHeaderVisibleVisualStateName, false);
    }

    UpdateIconRegion();
}

void TitleBar::OnWindowRectChanged(const winrt::InputNonClientPointerSource& sender, const winrt::WindowRectChangedEventArgs& args)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    UpdateIconRegion();
}

void TitleBar::OnBackButtonClick(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    m_backRequestedEventSource(*this, nullptr);
}

void TitleBar::OnPaneToggleButtonClick(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    m_paneToggleRequestedEventSource(*this, nullptr);
}

void TitleBar::UpdateIcon()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    auto const templateSettings = winrt::get_self<::TitleBarTemplateSettings>(TemplateSettings());
    if (auto const source = IconSource())
    {
        if (!m_iconViewbox.get())
        {
            m_iconViewbox.set(GetTemplateChildT<winrt::FrameworkElement>(s_iconViewboxPartName, *this));
        }

        // 55625016
        // AppWindowTitleBar's InputNonClientPointerSource currently resets all non-passthrough region rects on every interaction.
        // As such, we added extra event listeners to manually update the nonClientPointerSource::Icon rect as a workaround.
        if (auto const iconViewbox = m_iconViewbox.get())
        {
            m_iconLayoutUpdatedRevoker = iconViewbox.LayoutUpdated(winrt::auto_revoke, { this, &TitleBar::OnIconLayoutUpdated });
        }
        else
        {
            m_iconLayoutUpdatedRevoker.revoke();
        }

        if (const auto& nonClientPointerSource = GetInputNonClientPointerSource())
        {
            m_windowRectChangedToken = nonClientPointerSource.WindowRectChanged({ this, &TitleBar::OnWindowRectChanged });
        }
        else if (m_inputNonClientPointerSource)
        {
            m_inputNonClientPointerSource.WindowRectChanged(m_windowRectChangedToken);
            m_windowRectChangedToken.value = 0;
        }

        templateSettings->IconElement(SharedHelpers::MakeIconElementFrom(source));
        GoToState(s_iconVisibleVisualStateName, false);
    }
    else
    {
        m_iconLayoutUpdatedRevoker.revoke();

        if (m_inputNonClientPointerSource)
        {
            m_inputNonClientPointerSource.WindowRectChanged(m_windowRectChangedToken);
            m_windowRectChangedToken.value = 0;
        }

        templateSettings->IconElement(nullptr);
        GoToState(s_iconCollapsedVisualStateName, false);
    }
}

void TitleBar::OnIconLayoutUpdated(const winrt::IInspectable& sender, const winrt::IInspectable& args)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    UpdateIconRegion();
}

void TitleBar::OnContentLayoutUpdated(const winrt::IInspectable& /*sender*/, const winrt::IInspectable& /*args*/)
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    // Content layout has changed (children added/removed/resized at runtime).
    // Refresh the interactable elements list and drag region.
    UpdateInteractableElementsList();
    UpdateDragRegion();

    // If auto-refresh is disabled, unsubscribe after the first update.
    // This gives us one-shot behavior: the initial layout pass updates
    // drag regions, then we stop listening to avoid repeated tree walks.
    if (!AutoRefreshDragRegions())
    {
        m_contentLayoutUpdatedRevoker.revoke();
    }
}

// Static callback for IsDragRegion attached property changes.
// Walks up the visual tree to find the parent TitleBar and triggers an update of its drag regions.
// This handles dynamic changes to IsDragRegion at runtime (including hot reload scenarios).
// 
// Note: If element is not yet in the visual tree (e.g., during initial XAML parsing),
// GetParent returns null and we exit immediately. The TitleBar will discover the
// IsDragRegion value later via FindInteractableElements() during layout updates.
void TitleBar::OnIsDragRegionPropertyChanged(
    winrt::DependencyObject const& sender,
    winrt::DependencyPropertyChangedEventArgs const& /*args*/)
{
    // Walk up from sender to find the owning TitleBar and refresh its drag regions.
    // Note: If multiple elements have their IsDragRegion changed at the same time,
    // this will result in duplicate work. A future optimization could defer the update
    // using CompositionTarget.Rendered to coalesce multiple changes into a single pass.
    auto current = sender.try_as<winrt::DependencyObject>();
    while (current)
    {
        if (auto titleBar = current.try_as<winrt::TitleBar>())
        {
            if (auto titleBarImpl = winrt::get_self<TitleBar>(titleBar))
            {
                titleBarImpl->UpdateInteractableElementsList();
                titleBarImpl->UpdateDragRegion();
            }
            return;
        }
        current = winrt::VisualTreeHelper::GetParent(current);
    }
}

void TitleBar::UpdateBackButton()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (IsBackButtonVisible())
    {
        if (!m_backButton.get())
        {
            LoadBackButton();
        }

        GoToState(s_backButtonVisibleVisualStateName, false);
    }
    else
    {
        GoToState(s_backButtonCollapsedVisualStateName, false);
    }
    
    UpdateInteractableElementsList();
    UpdateLeftHeaderSpacing();
}

void TitleBar::UpdatePaneToggleButton()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (IsPaneToggleButtonVisible())
    {
        if (!m_paneToggleButton.get())
        {
            LoadPaneToggleButton();
        }

        GoToState(s_paneToggleButtonVisibleVisualStateName, false);
    }
    else
    {
        GoToState(s_paneToggleButtonCollapsedVisualStateName, false);
    }

    UpdateInteractableElementsList();
    UpdateLeftHeaderSpacing();
}

void TitleBar::UpdateHeight()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    GoToState((Content() == nullptr && LeftHeader() == nullptr && RightHeader() == nullptr) ?
        s_compactHeightVisualStateName : s_expandedHeightVisualStateName,
        false);
}

void TitleBar::UpdatePadding()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    // Set this even if the padding is kept below. XamlRoot.Changed refreshes the padding in that case.
    m_isPaddingForMirroredWindow = IsWindowMirrored();

    const auto appWindow = TryGetAppWindow();
    if (appWindow)
    {
        // TODO 50724421: Bind to appTitleBar Left and Right inset changed event.
        if (const auto appTitleBar = appWindow.TitleBar())
        {
            const auto leftInset = appTitleBar.LeftInset();
            const auto rightInset = appTitleBar.RightInset();

            // The insets can be negative while the window is minimized, and a column can't have a negative width.
            // Keep the current padding: XamlRoot.Changed is raised again when the window is restored.
            if (leftInset < 0 || rightInset < 0)
            {
                return;
            }

            // AppWindowTitleBar's LeftInset and RightInset are in physical pixels, but column widths
            // are in DIPs. Convert them, or the padding is too wide on displays scaled above 100%.
            double scale = 1.0;
            if (const auto xamlRoot = XamlRoot())
            {
                const double rasterizationScale = xamlRoot.RasterizationScale();
                if (rasterizationScale > 0.0)
                {
                    scale = rasterizationScale;
                }
            }

            if (const auto leftColumn = m_leftPaddingColumn.get())
            {
                const auto leftColumnInset =
                    (FlowDirection() == winrt::FlowDirection::LeftToRight ? leftInset : rightInset) / scale;

                TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR_DBL, METH_NAME, this,
                    L"LeftColumn width:",
                    leftColumnInset);
                
                leftColumn.Width(winrt::GridLengthHelper::FromPixels(leftColumnInset));
            }

            if (const auto rightColumn = m_rightPaddingColumn.get())
            {
                const auto rightColumnInset =
                    (FlowDirection() == winrt::FlowDirection::LeftToRight ? rightInset : leftInset) / scale;

                TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR_DBL, METH_NAME, this,
                    L"RightColumn width:",
                    rightColumnInset);
              
                rightColumn.Width(winrt::GridLengthHelper::FromPixels(rightColumnInset));
            }
        }
    }
}

void TitleBar::UpdateTitle()
{
    const winrt::hstring titleText = Title();

    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH_STR, METH_NAME, this, titleText.c_str());

    const auto appWindow = TryGetAppWindow();

    // Capture default title once.
    if (appWindow && !m_hasDefaultAppWindowTitle)
    {
        m_defaultAppWindowTitle = appWindow.Title();
        m_hasDefaultAppWindowTitle = true;
    }

    if (titleText.empty())
    {
        // Do not set appWindow.Title here. Reset is handled by ResetTitle via OnPropertyChanged.
        GoToState(s_titleTextCollapsedVisualStateName, false);
        return;
    }

    // Only set the window title if it actually needs to change.
    if (appWindow)
    {
        const auto currentTitle = appWindow.Title();
        if (currentTitle != titleText)
        {
            appWindow.Title(titleText);
        }
    }

    GoToState(s_titleTextVisibleVisualStateName, false);
}

void TitleBar::ResetTitle(winrt::hstring const& lastAppliedTitle)
{
    TITLEBAR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, nullptr);

    if (!m_hasDefaultAppWindowTitle)
    {
        return;
    }

    const auto appWindow = TryGetAppWindow();
    if (!appWindow)
    {
        return;
    }

    // Restore only if the current title matches what we previously applied
    const auto currentTitle = appWindow.Title();
    if (lastAppliedTitle == currentTitle && currentTitle != m_defaultAppWindowTitle)
    {
        appWindow.Title(m_defaultAppWindowTitle);
        m_hasDefaultAppWindowTitle = false;
    }
}

void TitleBar::UpdateSubtitle()
{
    const winrt::hstring subTitleText = Subtitle();

    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH_STR, METH_NAME, this, subTitleText.c_str());

    if (subTitleText.empty())
    {
        GoToState(s_subtitleTextCollapsedVisualStateName, false);
    }
    else
    {
        GoToState(s_subtitleTextVisibleVisualStateName, false);
    }
}

void TitleBar::UpdateLeftHeader()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (LeftHeader() == nullptr)
    {
        GoToState(s_leftHeaderCollapsedVisualStateName, false);
    }
    else
    {
        if (!m_leftHeaderArea.get())
        {
            m_leftHeaderArea.set(GetTemplateChildT<winrt::FrameworkElement>(s_leftHeaderPresenterPartName, *this));
        }
        GoToState(s_leftHeaderVisibleVisualStateName, false);
    }

    UpdateHeight();
    UpdateInteractableElementsList();
}

void TitleBar::UpdateContent()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    // Revoke previous handler
    m_contentLayoutUpdatedRevoker.revoke();

    if (Content() == nullptr)
    {
        GoToState(s_contentCollapsedVisualStateName, false);
    }
    else
    {
        if (!m_contentArea.get())
        {
            winrt::IControlProtected controlProtected{ *this };

            m_contentAreaGrid.set(GetTemplateChildT<winrt::Grid>(s_contentPresenterGridPartName, controlProtected));
            m_contentArea.set(GetTemplateChildT<winrt::FrameworkElement>(s_contentPresenterPartName, controlProtected));
        }

        // Always subscribe to LayoutUpdated which fires after Loaded + Measure + Arrange,
        // ensuring elements have valid bounds. If AutoRefreshDragRegions is false, the
        // handler will self-unregister after the first update (one-shot behavior).
        if (const auto content = Content().try_as<winrt::FrameworkElement>())
        {
            m_contentLayoutUpdatedRevoker = content.LayoutUpdated(winrt::auto_revoke, { this, &TitleBar::OnContentLayoutUpdated });
        }

        GoToState(s_contentVisibleVisualStateName, false);
    }

    UpdateHeight();
    UpdateInteractableElementsList();
}

void TitleBar::UpdateRightHeader()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (RightHeader() == nullptr)
    {
        GoToState(s_rightHeaderCollapsedVisualStateName, false);
    }
    else
    {
        if (!m_rightHeaderArea.get())
        {
            m_rightHeaderArea.set(GetTemplateChildT<winrt::FrameworkElement>(s_rightHeaderPresenterPartName, *this));
        }
        GoToState(s_rightHeaderVisibleVisualStateName, false);
    }

    UpdateHeight();
    UpdateInteractableElementsList();
}

// True if the window has the WS_EX_LAYOUTRTL style, which also moves the caption buttons to the left. It doesn't depend on
// FlowDirection: an app can set either one without the other.
bool TitleBar::IsWindowMirrored()
{
    const auto appWindowId = GetAppWindowId();
    if (appWindowId.Value == 0)
    {
        return false;
    }

    const auto hwnd = winrt::Microsoft::UI::GetWindowFromWindowId(appWindowId);
    return (::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
}

// Returns the bounds of an element in the coordinates that InputNonClientPointerSource uses.
winrt::Windows::Graphics::RectInt32 const TitleBar::GetBounds(const winrt::FrameworkElement& element)
{
    const auto transformBounds = element.TransformToVisual(nullptr);
    const auto width = element.ActualWidth();
    const auto height = element.ActualHeight();
    const auto bounds = transformBounds.TransformBounds(winrt::Rect{
        0.0f,
        0.0f,
        static_cast<float>(width),
        static_cast<float>(height) });

    const auto xamlRoot = XamlRoot();
    const auto scale = xamlRoot.RasterizationScale();
    auto returnRect = winrt::Windows::Graphics::RectInt32{
        static_cast<int32_t>(bounds.X * scale),
        static_cast<int32_t>(bounds.Y * scale),
        static_cast<int32_t>(bounds.Width * scale),
        static_cast<int32_t>(bounds.Height * scale),
    };

    if (IsWindowMirrored())
    {
        // XAML coordinates always start at the left edge, but InputNonClientPointerSource uses the client coordinates of
        // the window. Those start at the right edge in a mirrored window, and X increases to the left.
        const auto windowWidth = static_cast<int32_t>(std::lround(xamlRoot.Size().Width * scale));
        returnRect.X = windowWidth - returnRect.X - returnRect.Width;
    }

    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH_STR_STR,
        METH_NAME, this,
        element.Name().c_str(),
        TypeLogging::RectInt32ToString(returnRect).c_str());

    return returnRect;
}

// Once TitleBar control is set as the Window titlebar in developer codebehind, the entire region's input is marked as non-client
// and becomes non interactable. We need to punch out a hole for each interactable region in TitleBar. 
void TitleBar::UpdateDragRegion()
{
    if (!CanUpdateRegions())
    {
        return;
    }

    if (const auto& nonClientPointerSource = GetInputNonClientPointerSource())
    {
        const bool forceUpdate = std::exchange(m_forceDragRegionUpdate, false);

        if (!m_interactableElementsList.empty())
        {
            std::vector<winrt::Windows::Graphics::RectInt32> passthroughRects;

            // Get rects for each interactable element in TitleBar.
            for (const auto& frameworkElement : m_interactableElementsList)
            {
                const auto transparentRect = GetBounds(frameworkElement);

                if (transparentRect.X >= 0 || transparentRect.Y >= 0)
                {
                    passthroughRects.push_back(transparentRect);
                }
            }

            // Skip the SetRegionRects call if the rects haven't changed since last update.
            if (!forceUpdate &&
                passthroughRects.size() == m_previousPassthroughRects.size() &&
                std::equal(passthroughRects.begin(), passthroughRects.end(),
                    m_previousPassthroughRects.begin(),
                    [](const winrt::Windows::Graphics::RectInt32& a, const winrt::Windows::Graphics::RectInt32& b)
                    {
                        return a.X == b.X && a.Y == b.Y && a.Width == b.Width && a.Height == b.Height;
                    }))
            {
                TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Passthrough rects unchanged, skipping SetRegionRects");
                return;
            }

            TITLEBAR_TRACE_VERBOSE_DBG(*this, L"%s[0x%p](SetRegionRects - Size: %d)\n", METH_NAME, this, passthroughRects.size());

            m_previousPassthroughRects = passthroughRects;

            // Set list of rects as passthrough regions for the non-client area.
            nonClientPointerSource.SetRegionRects(winrt::NonClientRegionKind::Passthrough, passthroughRects);
        }
        else
        {
            // Skip if we already had no rects previously.
            if (!forceUpdate && m_previousPassthroughRects.empty())
            {
                return;
            }

            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Clear Passthrough RegionRects");

            m_previousPassthroughRects.clear();

            // There is no interactable areas. Clear previous passthrough rects.
            nonClientPointerSource.ClearRegionRects(winrt::NonClientRegionKind::Passthrough);
        }
    }
}

void TitleBar::UpdateIconRegion()
{
    if (!CanUpdateRegions())
    {
        return;
    }

    if (const auto& nonClientPointerSource = GetInputNonClientPointerSource())
    {
        if (IconSource())
        {
            if (const auto iconViewbox = m_iconViewbox.get())
            {               
                std::vector<winrt::Windows::Graphics::RectInt32> iconRects;

                const auto iconRect = GetBounds(iconViewbox);

                if (iconRect.X >= 0 || iconRect.Y >= 0)
                {
                    iconRects.push_back(iconRect);
                }

                TITLEBAR_TRACE_VERBOSE_DBG(*this, L"%s[0x%p](Set Icon RegionRects)\n", METH_NAME, this);

                nonClientPointerSource.SetRegionRects(winrt::NonClientRegionKind::Icon, iconRects);
            }
        }
        else
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Clear Icon RegionRects");

            nonClientPointerSource.ClearRegionRects(winrt::NonClientRegionKind::Icon);
        }
    }
}

void TitleBar::UpdateInteractableElementsList()
{
    m_interactableElementsList.clear();

    if (IsBackButtonVisible() && IsBackButtonEnabled())
    {
        if (const auto backButton = m_backButton.get())
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Append backButton to m_interactableElementsList");

            m_interactableElementsList.push_back(backButton);
        }
    }

    if (IsPaneToggleButtonVisible())
    {
        if (const auto paneToggleButton = m_paneToggleButton.get())
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Append paneToggleButton to m_interactableElementsList");

            m_interactableElementsList.push_back(paneToggleButton);
        }
    }

    if (LeftHeader() != nullptr)
    {
        if (const auto leftHeaderArea = m_leftHeaderArea.get())
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Append headerArea to m_interactableElementsList");

            m_interactableElementsList.push_back(leftHeaderArea);
        }
    }

    if (Content() != nullptr)
    {
        if (const auto contentArea = m_contentArea.get())
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Find controls in contentArea");

            // Recursively find interactive controls, respecting IsDragRegion
            FindInteractableElements(contentArea, false);
        }
    }

    if (RightHeader() != nullptr)
    {
        if (const auto rightHeaderArea = m_rightHeaderArea.get())
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Append footerArea to m_interactableElementsList");

            m_interactableElementsList.push_back(rightHeaderArea);
        }
    }

    TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR_INT, METH_NAME, this,
        L"m_interactableElementsList Size:",
        m_interactableElementsList.size());
}

void TitleBar::UpdateLeftHeaderSpacing()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    GoToState(
        IsBackButtonVisible() == IsPaneToggleButtonVisible() ?
        s_defaultSpacingVisualStateName : s_negativeInsetVisualStateName,
        false);
}

void TitleBar::RecomputeDragRegions()
{
    TITLEBAR_TRACE_INFO(*this, TRACE_MSG_METH, METH_NAME, this);

    // Force a synchronous layout pass so the visual tree reflects any
    // recently added/removed children and elements have valid bounds.
    UpdateLayout();

    UpdateInteractableElementsList();
    UpdateDragRegion();
}

void TitleBar::UpdateAutoRefreshDragRegions()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    if (AutoRefreshDragRegions())
    {
        // Re-subscribe to LayoutUpdated if not already subscribed
        // (it may have been revoked by the one-shot unregister in OnContentLayoutUpdated).
        if (Content() != nullptr)
        {
            if (const auto content = Content().try_as<winrt::FrameworkElement>())
            {
                m_contentLayoutUpdatedRevoker = content.LayoutUpdated(winrt::auto_revoke, { this, &TitleBar::OnContentLayoutUpdated });
            }
        }

        // Recompute interactable elements now so drag regions are current immediately.
        // Note: UpdateDragRegion() is not called here because OnPropertyChanged already
        // calls it unconditionally after this method returns.
        UpdateInteractableElementsList();
    }
    else
    {
        // App opted out of automatic refresh — stop listening.
        m_contentLayoutUpdatedRevoker.revoke();
    }
}

void TitleBar::LoadBackButton()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    m_backButton.set(GetTemplateChildT<winrt::Button>(s_backButtonPartName, *this));

    if (const auto backButton = m_backButton.get())
    {
        m_backButtonClickRevoker = backButton.Click(winrt::auto_revoke, { this, &TitleBar::OnBackButtonClick });

        // Do localization for the back button
        if (winrt::AutomationProperties::GetName(backButton).empty())
        {
            const auto backButtonName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationBackButtonName);
            winrt::AutomationProperties::SetName(backButton, backButtonName);
        }

        // Setup the tooltip for the back button
        const auto tooltip = winrt::ToolTip();
        const auto backButtonTooltipText = ResourceAccessor::GetLocalizedStringResource(SR_NavigationBackButtonToolTip);
        tooltip.Content(box_value(backButtonTooltipText));
        winrt::ToolTipService::SetToolTip(backButton, tooltip);
    }
}

void TitleBar::LoadPaneToggleButton()
{
    TITLEBAR_TRACE_VERBOSE(*this, TRACE_MSG_METH, METH_NAME, this);

    m_paneToggleButton.set(GetTemplateChildT<winrt::Button>(s_paneToggleButtonPartName, *this));

    if (const auto paneToggleButton = m_paneToggleButton.get())
    {
        m_paneToggleButtonClickRevoker = paneToggleButton.Click(winrt::auto_revoke, { this, &TitleBar::OnPaneToggleButtonClick });

        // Do localization for paneToggleButton
        if (winrt::AutomationProperties::GetName(paneToggleButton).empty())
        {
            const auto paneToggleButtonName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationButtonToggleName);
            winrt::AutomationProperties::SetName(paneToggleButton, paneToggleButtonName);
        }

        // Setup the tooltip for the paneToggleButton
        const auto tooltip = winrt::ToolTip();
        tooltip.Content(box_value(winrt::AutomationProperties::GetName(paneToggleButton)));
        winrt::ToolTipService::SetToolTip(paneToggleButton, tooltip);
    }
}

winrt::WindowId TitleBar::GetAppWindowId()
{
    winrt::WindowId appWindowId{};

    if (auto xamlRoot = XamlRoot())
    {
        if (auto contentIslandEnvironment = xamlRoot.ContentIslandEnvironment())
        {
            appWindowId = contentIslandEnvironment.AppWindowId();
        }
    }

    if (appWindowId.Value != m_lastAppWindowId.Value)
    {
        m_lastAppWindowId = appWindowId;

        UnregisterRegionsChanged();
        m_inputNonClientPointerSource = nullptr;

        m_appWindow = nullptr;

        // These were set on the previous window. Forget them, or UpdateDragRegion skips setting the same ones on this window.
        m_previousPassthroughRects.clear();
    }

    return appWindowId;
}

winrt::InputNonClientPointerSource const& TitleBar::GetInputNonClientPointerSource()
{
    auto appWindowId = GetAppWindowId();

    if (!m_inputNonClientPointerSource && appWindowId.Value != 0)
    {
        m_inputNonClientPointerSource = winrt::InputNonClientPointerSource::GetForWindowId(appWindowId);

        // There is no event for a window being mirrored, but the regions of its caption buttons change with it. This is also
        // raised for the regions that the TitleBar sets itself, and then nothing has to be updated.
        // InputNonClientPointerSource doesn't support weak references, so auto_revoke can't be used.
        const auto weakThis = winrt::make_weak(static_cast<winrt::TitleBar>(*this));
        m_regionsChangedToken = m_inputNonClientPointerSource.RegionsChanged(
            [weakThis](const winrt::InputNonClientPointerSource&, const winrt::NonClientRegionsChangedEventArgs&)
            {
                if (const auto strongThis = weakThis.get())
                {
                    const auto titleBar = winrt::get_self<TitleBar>(strongThis);
                    if (titleBar->IsLoaded())
                    {
                        titleBar->UpdateIfWindowMirroringChanged();
                    }
                }
            });
    }

    return m_inputNonClientPointerSource;
}

// Helper to retrieve and cache AppWindow for current WindowId
winrt::Microsoft::UI::Windowing::AppWindow TitleBar::TryGetAppWindow()
{
    const auto appWindowId = GetAppWindowId();
    if (appWindowId.Value == 0)
    {
        m_appWindow = nullptr;
        return nullptr;
    }

    // Refresh cache if WindowId changed or cache is empty
    if (!m_appWindow)
    {
        m_appWindow = winrt::Microsoft::UI::Windowing::AppWindow::GetFromWindowId(appWindowId);
    }

    return m_appWindow;
}

void TitleBar::FindInteractableElements(const winrt::DependencyObject& element, bool parentIsDragRegion)
{
    if (!element)
    {
        return;
    }

    auto const uiElement = element.try_as<winrt::UIElement>();

    // All children from VisualTreeHelper should be UIElements; bail out if not.
    if (!uiElement)
    {
        return;
    }

    // Skip elements that are not visible or not hit-testable.
    // Note: UIElement.IsHitTestVisible() is a separate property and does NOT reflect Visibility.
    // We must check Visibility explicitly to skip Collapsed elements.
    if (uiElement.Visibility() != winrt::Visibility::Visible || !uiElement.IsHitTestVisible())
    {
        return;
    }

    bool currentIsDragRegion = parentIsDragRegion;

    // Check if IsDragRegion is explicitly set (non-null) on this element.
    // IReference<bool>: null = unset, false = clickable, true = draggable.
    auto const isDragRegion = winrt::TitleBar::GetIsDragRegion(uiElement);
    if (isDragRegion != nullptr)
    {
        if (!isDragRegion.Value())
        {
            // IsDragRegion=false: Add this entire element as interactable and stop recursing
            // into its children (the element's bounds cover all its internal elements).
            if (auto const fe = uiElement.try_as<winrt::FrameworkElement>())
            {
                TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this,
                    fe.Name().empty() ? L"(element with IsDragRegion=false)" : fe.Name().c_str());
                m_interactableElementsList.push_back(fe);
            }
            return;
        }

        // IsDragRegion=true: This element is explicitly marked as a drag region.
        // If it's a Control, treat the entire control as draggable — don't recurse
        // into its template children. Only recurse for non-Control containers (e.g. Panel)
        // where children may override with IsDragRegion=false.
        if (uiElement.try_as<winrt::Control>())
        {
            TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Control with IsDragRegion=true, skipping subtree");
            return;
        }

        TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this, L"Element with IsDragRegion=true, recursing children");
        currentIsDragRegion = true;
    }

    // Check if this element is an interactive control (Button, TextBox, ComboBox, etc.)
    // Only apply auto-detection when not inside a parent with IsDragRegion=true.
    if (!currentIsDragRegion)
    {
        if (auto const control = uiElement.try_as<winrt::Control>())
        {
            if (control.IsEnabled())
            {
                // Add enabled control as interactable. Don't recurse into children —
                // the control's bounds already cover all its internal elements.
                TITLEBAR_TRACE_VERBOSE_DBG(*this, TRACE_MSG_METH_STR, METH_NAME, this,
                    control.Name().empty() ? L"(unnamed control)" : control.Name().c_str());
                m_interactableElementsList.push_back(control);
                return;
            }
            // Disabled controls: fall through to recurse into children,
            // propagating currentIsDragRegion to preserve ancestor intent.
        }
    }

    // Recursively process all children in the visual tree (for Panels, disabled controls, etc.)
    const auto childCount = winrt::VisualTreeHelper::GetChildrenCount(element);
    for (int i = 0; i < childCount; i++)
    {
        FindInteractableElements(winrt::VisualTreeHelper::GetChild(element, i), currentIsDragRegion);
    }
}
