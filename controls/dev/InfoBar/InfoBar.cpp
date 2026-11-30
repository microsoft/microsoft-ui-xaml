// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "InfoBar.h"
#include "InfoBarClosingEventArgs.h"
#include "InfoBarClosedEventArgs.h"
#include "InfoBarTemplateSettings.h"
#include "InfoBarAutomationPeer.h"
#include "RuntimeProfiler.h"
#include "ResourceAccessor.h"
#include "../ResourceHelper/Utils.h"

#ifdef MUX_PRERELEASE
#include "InfoBarOpenedEventArgs.h"
#endif

static constexpr wstring_view c_closeButtonName{ L"CloseButton"sv };
static constexpr wstring_view c_iconTextBlockName{ L"StandardIcon"sv };

InfoBar::InfoBar()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_InfoBar);

    SetValue(s_TemplateSettingsProperty, winrt::make<::InfoBarTemplateSettings>());

    RegisterPropertyChangedCallback(winrt::Control::ForegroundProperty(), { this, &InfoBar::OnForegroundChanged });

    SetDefaultStyleKey(this);
}

winrt::AutomationPeer InfoBar::OnCreateAutomationPeer()
{
    return winrt::make<InfoBarAutomationPeer>(*this);
}

void InfoBar::OnApplyTemplate()
{
    m_applyTemplateCalled = true;

    winrt::IControlProtected controlProtected{ *this };

    if (const auto closeButton = GetTemplateChildT<winrt::Button>(c_closeButtonName, controlProtected))
    {
        m_closeButtonClickRevoker = closeButton.Click(winrt::auto_revoke, { this, &InfoBar::OnCloseButtonClick });

        // Do localization for the close button
        if (winrt::AutomationProperties::GetName(closeButton).empty())
        {
            const auto closeButtonName = ResourceAccessor::GetLocalizedStringResource(SR_InfoBarCloseButtonName);
            winrt::AutomationProperties::SetName(closeButton, closeButtonName);
        }
        // Setup the tooltip for the close button
        auto tooltip = winrt::ToolTip();
        const auto closeButtonTooltipText = ResourceAccessor::GetLocalizedStringResource(SR_InfoBarCloseButtonTooltip);
        tooltip.Content(box_value(closeButtonTooltipText));
        winrt::ToolTipService::SetToolTip(closeButton, tooltip);
    }

    if (const auto iconTextblock = GetTemplateChildT<winrt::FrameworkElement>(c_iconTextBlockName, controlProtected))
    {
        m_standardIconTextBlock.set(iconTextblock);
        winrt::AutomationProperties::SetName(iconTextblock, ResourceAccessor::GetLocalizedStringResource(GetIconSeverityLevelResourceName(Severity())));
    }

    winrt::AutomationProperties::SetLocalizedLandmarkType(*this, ResourceAccessor::GetLocalizedStringResource(SR_InfoBarCustomLandmarkName));

    UpdateVisibility(m_notifyOpen, true);
    m_notifyOpen = false;

    UpdateSeverity();
    UpdateIcon();
    UpdateIconVisibility();
    UpdateCloseButton();
    UpdateForeground();
    UpdateContentPosition();
}

void InfoBar::OnCloseButtonClick(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    m_closeButtonClickEventSource(*this, nullptr);
    m_lastCloseReason = winrt::InfoBarCloseReason::CloseButton;
    IsOpen(false);
}

void InfoBar::RaiseClosingEvent()
{
    auto const args = winrt::make_self<InfoBarClosingEventArgs>();
    args->Reason(m_lastCloseReason);

    m_closingEventSource(*this, *args);

    if (!args->Cancel())
    {
        UpdateVisibility();
        RaiseClosedEvent();
    }
    else
    {
        // The developer has changed the Cancel property to true,
        // so we need to revert the IsOpen property to true.
        IsOpen(true);
    }
}

void InfoBar::RaiseClosedEvent()
{
    auto const args = winrt::make_self<InfoBarClosedEventArgs>();
    args->Reason(m_lastCloseReason);
    m_closedEventSource(*this, *args);
}

void InfoBar::RaiseOpenedEvent()
{
#ifdef MUX_PRERELEASE
    auto const openedEventArgs = winrt::make_self<InfoBarOpenedEventArgs>();
    m_openedEventSource(*this, *openedEventArgs);
#endif
}

void InfoBar::OnIsOpenPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (IsOpen())
    {
        //Reset the close reason to the default value of programmatic.
        m_lastCloseReason = winrt::InfoBarCloseReason::Programmatic;
        UpdateVisibility();

        RaiseOpenedEvent();
    }
    else
    {
        RaiseClosingEvent();
    }
}

void InfoBar::OnTitlePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateContentPosition();
}

void InfoBar::OnMessagePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateContentPosition();
}

void InfoBar::OnActionButtonPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateContentPosition();
}

void InfoBar::OnSeverityPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateSeverity();
}

void InfoBar::OnIconSourcePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateIcon();
    UpdateIconVisibility();
}

void InfoBar::OnIsIconVisiblePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateIconVisibility();
}

void InfoBar::OnIsClosablePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateCloseButton();
}

void InfoBar::UpdateVisibility(bool notify, bool force)
{
    auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(*this).try_as<winrt::InfoBarAutomationPeer>();
    if (!m_applyTemplateCalled)
    {
        // ApplyTemplate() hasn't been called yet but IsOpen has already been set.
        // Since this method will be called again shortly from ApplyTemplate, we'll just wait and send a notification then.
        m_notifyOpen = true;
    }
    else
    {
        // Don't do any work if nothing has changed (unless we are forcing a update)
        if (force || IsOpen() != m_isVisible)
        {
            if (IsOpen())
            {
                if (notify && peer)
                {
                    auto const notificationString = StringUtil::FormatString(
                        ResourceAccessor::GetLocalizedStringResource(SR_InfoBarOpenedNotification),
                        ResourceAccessor::GetLocalizedStringResource(GetIconSeverityLevelResourceName(Severity())).data(),
                        Title().data(),
                        Message().data());

                    winrt::get_self<InfoBarAutomationPeer>(peer)->RaiseOpenedEvent(Severity(), notificationString);
                }

                winrt::VisualStateManager::GoToState(*this, L"InfoBarVisible", false);
                winrt::AutomationProperties::SetAccessibilityView(*this, winrt::AccessibilityView::Control);
                m_isVisible = true;
            }
            else
            {
                if (notify && peer)
                {
                    auto const notificationString = ResourceAccessor::GetLocalizedStringResource(SR_InfoBarClosedNotification);

                    winrt::get_self<InfoBarAutomationPeer>(peer)->RaiseClosedEvent(Severity(), notificationString);
                }

                winrt::VisualStateManager::GoToState(*this, L"InfoBarCollapsed", false);
                winrt::AutomationProperties::SetAccessibilityView(*this, winrt::AccessibilityView::Raw);
                m_isVisible = false;
            }
        }
    }
}

void InfoBar::UpdateSeverity()
{
    auto severityState = L"Informational";

    switch (Severity())
    {
        case winrt::InfoBarSeverity::Informational:
            break;
        case winrt::InfoBarSeverity::Success:
            severityState = L"Success";
            break;
        case winrt::InfoBarSeverity::Warning:
            severityState = L"Warning";
            break;
        case winrt::InfoBarSeverity::Error:
            severityState = L"Error";
            break;
    };

    if (const auto iconTextblock = m_standardIconTextBlock.get())
    {
        winrt::AutomationProperties::SetName(iconTextblock, ResourceAccessor::GetLocalizedStringResource(GetIconSeverityLevelResourceName(Severity())));
    }

    winrt::VisualStateManager::GoToState(*this, severityState, false);
}

void InfoBar::UpdateIcon()
{
    auto const templateSettings = winrt::get_self<::InfoBarTemplateSettings>(TemplateSettings());
    if (auto const source = IconSource())
    {
        templateSettings->IconElement(SharedHelpers::MakeIconElementFrom(source));
    }
    else
    {
        templateSettings->IconElement(nullptr);
    }
}

void InfoBar::UpdateIconVisibility()
{
    winrt::VisualStateManager::GoToState(*this, IsIconVisible() ? (IconSource() ? L"UserIconVisible" : L"StandardIconVisible") : L"NoIconVisible", false);
}

void InfoBar::UpdateCloseButton()
{
    winrt::VisualStateManager::GoToState(*this, IsClosable() ? L"CloseButtonVisible" : L"CloseButtonCollapsed", false);
}

void InfoBar::OnForegroundChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    UpdateForeground();
}

void InfoBar::UpdateForeground()
{
    // If Foreground is set, then change Title and Message Foreground to match.
    winrt::VisualStateManager::GoToState(*this, ReadLocalValue(winrt::Control::ForegroundProperty()) == winrt::DependencyProperty::UnsetValue() ? L"ForegroundNotSet" : L"ForegroundSet", false);
}

void InfoBar::UpdateContentPosition()
{
    // If we don't have either a title or a message, then the content should move up
    winrt::VisualStateManager::GoToState(*this, Title().empty() && Message().empty() && !ActionButton() ? L"NoBannerContent" : L"BannerContent", false);
}
const winrt::hstring InfoBar::GetSeverityLevelResourceName(winrt::InfoBarSeverity severity)
{
    switch (severity)
    {
    case winrt::InfoBarSeverity::Informational: return SR_InfoBarSeverityInformationalName;
    case winrt::InfoBarSeverity::Success: return SR_InfoBarSeveritySuccessName;
    case winrt::InfoBarSeverity::Warning: return SR_InfoBarSeverityWarningName;
    case winrt::InfoBarSeverity::Error: return SR_InfoBarSeverityErrorName;
    };
    return SR_InfoBarSeverityInformationalName;
}

const winrt::hstring InfoBar::GetIconSeverityLevelResourceName(winrt::InfoBarSeverity severity)
{
    switch (severity)
    {
    case winrt::InfoBarSeverity::Informational: return SR_InfoBarIconSeverityInformationalName;
    case winrt::InfoBarSeverity::Success: return SR_InfoBarIconSeveritySuccessName;
    case winrt::InfoBarSeverity::Warning: return SR_InfoBarIconSeverityWarningName;
    case winrt::InfoBarSeverity::Error: return SR_InfoBarIconSeverityErrorName;
    };
    return SR_InfoBarIconSeverityInformationalName;
}
