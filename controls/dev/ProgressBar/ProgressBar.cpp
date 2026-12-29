// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ProgressBar.h"
#include "ProgressBarAutomationPeer.h"
#include "RuntimeProfiler.h"
#include "ResourceAccessor.h"

ProgressBar::ProgressBar()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_ProgressBar);

    SetDefaultStyleKey(this);

    SizeChanged({ this, &ProgressBar::OnSizeChanged });

    // NOTE: This is necessary only because Value isn't one of OUR properties, it's implemented in RangeBase.
    // If it was one of ProgressBar's properties, defined in the IDL, you'd do it differently (see IsIndeterminate).
    RegisterPropertyChangedCallback(winrt::RangeBase::ValueProperty(), { this, &ProgressBar::OnIndicatorWidthComponentChanged });
    RegisterPropertyChangedCallback(winrt::RangeBase::MinimumProperty(), { this, &ProgressBar::OnIndicatorWidthComponentChanged });
    RegisterPropertyChangedCallback(winrt::RangeBase::MaximumProperty(), { this, &ProgressBar::OnIndicatorWidthComponentChanged });
    RegisterPropertyChangedCallback(winrt::Control::PaddingProperty(), { this, &ProgressBar::OnIndicatorWidthComponentChanged });
    RegisterPropertyChangedCallback(winrt::UIElement::VisibilityProperty(), { this, &ProgressBar::OnVisibilityPropertyChanged });
    RegisterPropertyChangedCallback(winrt::Control::ForegroundProperty(), { this, &ProgressBar::OnForegroundPropertyChanged });

    SetValue(s_TemplateSettingsProperty, winrt::make<::ProgressBarTemplateSettings>());
}

winrt::AutomationPeer ProgressBar::OnCreateAutomationPeer()
{
    return winrt::make<ProgressBarAutomationPeer>(*this);
}


void ProgressBar::OnApplyTemplate()
{
    winrt::IControlProtected controlProtected{ *this };

    // NOTE: Example of how named parts are loaded from the template. Important to remember that it's possible for
    // any of them not to be found, since devs can replace the template with their own.

    m_layoutRoot.set(GetTemplateChildT<winrt::Grid>(s_LayoutRootName, controlProtected));
    m_determinateProgressBarIndicator.set(GetTemplateChildT<winrt::Rectangle>(s_DeterminateProgressBarIndicatorName, controlProtected));
    m_indeterminateProgressBarIndicator.set(GetTemplateChildT<winrt::Rectangle>(s_IndeterminateProgressBarIndicatorName, controlProtected));
    m_indeterminateProgressBarIndicator2.set(GetTemplateChildT<winrt::Rectangle>(s_IndeterminateProgressBarIndicator2Name, controlProtected));

    m_isFillStateActive = false; // A new template starts without any state.
    UpdateStates();
}

void ProgressBar::OnSizeChanged(const winrt::IInspectable&, const winrt::IInspectable&)
{
    SetProgressBarIndicatorWidth();
    UpdateWidthBasedTemplateSettings();
}

void ProgressBar::OnIndicatorWidthComponentChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args)
{
    // NOTE: This hits when the Value property changes, because we called RegisterPropertyChangedCallback.
    SetProgressBarIndicatorWidth();
}

void ProgressBar::OnIsIndeterminatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    // NOTE: This hits when IsIndeterminate changes because we set MUX_PROPERTY_CHANGED_CALLBACK to true in the idl.
    SetProgressBarIndicatorWidth();
    UpdateStates();
}

void ProgressBar::OnShowPausedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    SetProgressBarIndicatorWidth();
    UpdateStates();
}

void ProgressBar::OnVisibilityPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty& args)
{
    UpdateStates();
}

void ProgressBar::OnForegroundPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    if (ShowError() || ShowPaused())
    {
        if (m_isFillStateActive)
        {
            // Leave the current Fill state through Updating so re-entering it reapplies the status Fill
            // over the TemplateBinding update.
            winrt::VisualStateManager::GoToState(*this, s_UpdatingStateName, false);
            m_isFillStateActive = false;
        }
        UpdateStates();
    }
}

void ProgressBar::OnShowErrorPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    SetProgressBarIndicatorWidth();
    UpdateStates();
}

void ProgressBar::UpdateStates()
{
    if (IsIndeterminate() && Visibility() == winrt::Visibility::Visible)
    {
        if (ShowError())
        {
            GoToStatusState(s_IndeterminateErrorStateName, s_IndeterminateErrorFillStateName);
        }
        else if (ShowPaused())
        {
            GoToStatusState(s_IndeterminatePausedStateName, s_IndeterminatePausedFillStateName);
        }
        else
        {
            m_isFillStateActive = false;
            winrt::VisualStateManager::GoToState(*this, s_IndeterminateStateName, true);
        }
        UpdateWidthBasedTemplateSettings();
    }
    else
    {
        if (ShowError())
        {
            GoToStatusState(s_ErrorStateName, s_ErrorFillStateName);
        }
        else if(ShowPaused())
        {
            GoToStatusState(s_PausedStateName, s_PausedFillStateName);
        }
        else
        {
            m_isFillStateActive = false;
            winrt::VisualStateManager::GoToState(*this, s_DeterminateStateName, true);
        }
    }

}

void ProgressBar::GoToStatusState(const wstring_view& stateName, const wstring_view& fillStateName)
{
    // The status states animate the Color of a SolidColorBrush. For any other Foreground the template has states that
    // set the whole Fill instead. From one of those the bar can't go straight to a status state: animating the Color of
    // a Fill that a state has set would end the template's binding to Foreground.
    if (m_isFillStateActive || !Foreground().try_as<winrt::SolidColorBrush>())
    {
        // An app's own template may not have the Fill states.
        m_isFillStateActive = winrt::VisualStateManager::GoToState(*this, fillStateName, true);
    }

    if (!m_isFillStateActive)
    {
        winrt::VisualStateManager::GoToState(*this, stateName, true);
    }
}

double LayoutRound(const double value, const double scaleFactor)
{
    return round(value * scaleFactor) / scaleFactor;
}

void ProgressBar::SetProgressBarIndicatorWidth()
{
    const auto templateSettings = winrt::get_self<::ProgressBarTemplateSettings>(TemplateSettings());

    if (auto&& progressBar = m_layoutRoot.get())
    {
        if (auto&& determinateProgressBarIndicator = m_determinateProgressBarIndicator.get())
        {
            const double progressBarWidth = progressBar.ActualWidth();
            const double prevIndicatorWidth = determinateProgressBarIndicator.ActualWidth();
            const double maximum = Maximum();
            const double minimum = Minimum();
            const auto padding = Padding();
            const auto borderThickness = BorderThickness();

            // Round the border width, if necessary. Note that the Left and Right values of BorderThickness
            // should be individually rounded (see CBorder::GetLayoutRoundedThickness).
            double scaleFactor = 1.0;  // Assuming a 1.0 scale factor when no XamlRoot is available at the moment.
            if (auto const& xamlRoot = progressBar.XamlRoot())
            {
                scaleFactor = xamlRoot.RasterizationScale();
            }
            const double roundedBorderWidth = progressBar.UseLayoutRounding() ?
                (LayoutRound(borderThickness.Left, scaleFactor) + LayoutRound(borderThickness.Right, scaleFactor)) :
                (borderThickness.Left + borderThickness.Right);

            const double paddingAndBorderWidth = (padding.Left + padding.Right) + roundedBorderWidth;
            const double maxIndicatorWidth = std::max(progressBarWidth - paddingAndBorderWidth, 0.0);

            // Adds "Updating" state in between to trigger RepositionThemeAnimation Visual Transition
            // in ProgressBar.xaml when reverting back to previous state
            if (ShowError() && !m_isFillStateActive)
            {
                GoToStatusState(s_UpdatingWithErrorStateName, s_ErrorFillStateName);
            }
            else
            {
                m_isFillStateActive = false;
                winrt::VisualStateManager::GoToState(*this, s_UpdatingStateName, true);
            }

            if (IsIndeterminate())
            {
                determinateProgressBarIndicator.Width(0);

                if (auto&& indeterminateProgressBarIndicator = m_indeterminateProgressBarIndicator.get())
                {
                    indeterminateProgressBarIndicator.Width(maxIndicatorWidth * 0.4); // 40% of ProgressBar Width
                }

                if (auto&& indeterminateProgressBarIndicator2 = m_indeterminateProgressBarIndicator2.get())
                {
                    if (ShowPaused() || ShowError()) // If IndeterminatePaused or IndeterminateError
                    {
                        indeterminateProgressBarIndicator2.Width(maxIndicatorWidth); // 100% of ProgressBar Width
                    }
                    else
                    {
                        indeterminateProgressBarIndicator2.Width(maxIndicatorWidth * 0.6); // 60% of ProgressBar Width
                    }
                    
                }
            }
            else if (std::abs(maximum - minimum) > DBL_EPSILON)
            {
                const double increment = maxIndicatorWidth / (maximum - minimum);
                const double indicatorWidth = increment * (Value() - minimum);
                const double widthDelta = indicatorWidth - prevIndicatorWidth;
                templateSettings->IndicatorLengthDelta(-widthDelta);
                determinateProgressBarIndicator.Width(indicatorWidth);
            }
            else
            {
                determinateProgressBarIndicator.Width(0); // Error
            }

            UpdateStates(); // Reverts back to previous state
        }
    }
}

void ProgressBar::UpdateWidthBasedTemplateSettings()
{
    const auto templateSettings = winrt::get_self<::ProgressBarTemplateSettings>(TemplateSettings());

    const auto [width, height] = [progressBar = m_layoutRoot.get()]()
    {
        if (progressBar)
        {
            const float width = static_cast<float>(progressBar.ActualWidth());
            const float height = static_cast<float>(progressBar.ActualHeight());
            return std::make_tuple(width, height);
        }
        return std::make_tuple(0.0f, 0.0f);
    }();

    const double indeterminateProgressBarIndicatorWidth = width * 0.4; // Indicator width at 40% of ProgressBar
    const double indeterminateProgressBarIndicatorWidth2 = width * 0.6; // Indicator width at 60% of ProgressBar

    templateSettings->ContainerAnimationStartPosition(indeterminateProgressBarIndicatorWidth * -1.0); // Position at -100%
    templateSettings->ContainerAnimationEndPosition(indeterminateProgressBarIndicatorWidth * 3.0); // Position at 300%

    templateSettings->Container2AnimationStartPosition(indeterminateProgressBarIndicatorWidth2 * -1.5); // Position at -150%
    templateSettings->Container2AnimationEndPosition(indeterminateProgressBarIndicatorWidth2 * 1.66); // Position at 166%

    templateSettings->ContainerAnimationMidPosition(0);

    const auto rectangle = [width, height, padding = Padding()]()
    {
        const auto returnValue = winrt::RectangleGeometry();
        returnValue.Rect({
            static_cast<float>(padding.Left),
            static_cast<float>(padding.Top),
            width - static_cast<float>(padding.Right + padding.Left),
            height - static_cast<float>(padding.Bottom + padding.Top)
            });
        return returnValue;
    }();

    templateSettings->ClipRect(rectangle);

    // TemplateSetting properties from WUXC for backwards compatibility.
    templateSettings->EllipseAnimationEndPosition((1.0 / 3.0) * width);
    templateSettings->EllipseAnimationWellPosition((2.0 / 3.0) * width);

    if (width <= 180.0)
    {
        // Small ellipse diameter and offset.
        templateSettings->EllipseDiameter(4.0);
        templateSettings->EllipseOffset(4.0);
    }
    else if (width <= 280.0)
    {
        // Medium ellipse diameter and offset.
        templateSettings->EllipseDiameter(5.0);
        templateSettings->EllipseOffset(7.0);
    }
    else
    {
        // Large ellipse diameter and offset.
        templateSettings->EllipseDiameter(6.0);
        templateSettings->EllipseOffset(9.0);
    }
}
