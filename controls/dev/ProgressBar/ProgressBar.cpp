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

    UpdateOrientationVisualState();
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

void ProgressBar::OnOrientationPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateOrientationVisualState();
    SetProgressBarIndicatorWidth();
    UpdateWidthBasedTemplateSettings();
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

void ProgressBar::OnShowErrorPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    SetProgressBarIndicatorWidth();
    UpdateStates();
}

void ProgressBar::UpdateOrientationVisualState()
{
    const auto stateName = Orientation() == winrt::Orientation::Vertical ? s_VerticalStateName : s_HorizontalStateName;
    winrt::VisualStateManager::GoToState(*this, stateName, false);
}

void ProgressBar::UpdateStates()
{
    const bool isVertical = Orientation() == winrt::Orientation::Vertical;

    if (IsIndeterminate() && Visibility() == winrt::Visibility::Visible)
    {
        if (ShowError())
        {
            winrt::VisualStateManager::GoToState(*this, isVertical ? s_IndeterminateErrorVerticalStateName : s_IndeterminateErrorStateName, true);
        }
        else if (ShowPaused())
        {
            winrt::VisualStateManager::GoToState(*this, isVertical ? s_IndeterminatePausedVerticalStateName : s_IndeterminatePausedStateName, true);
        }
        else
        {
            winrt::VisualStateManager::GoToState(*this, isVertical ? s_IndeterminateVerticalStateName : s_IndeterminateStateName, true);
        }
        UpdateWidthBasedTemplateSettings();
    }
    else
    {
        if (ShowError())
        {
            winrt::VisualStateManager::GoToState(*this, s_ErrorStateName, true);
        }
        else if(ShowPaused())
        {
            winrt::VisualStateManager::GoToState(*this, s_PausedStateName, true);
        }
        else
        {
            winrt::VisualStateManager::GoToState(*this, s_DeterminateStateName, true);
        }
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
            const bool isVertical = Orientation() == winrt::Orientation::Vertical;
            const double progressBarLength = isVertical ? progressBar.ActualHeight() : progressBar.ActualWidth();
            const double prevIndicatorLength = isVertical ? determinateProgressBarIndicator.ActualHeight() : determinateProgressBarIndicator.ActualWidth();
            const double maximum = Maximum();
            const double minimum = Minimum();
            const auto padding = Padding();
            const auto borderThickness = BorderThickness();

            // Round the border thickness along the primary axis, if necessary. Note that opposite sides of
            // BorderThickness should be individually rounded (see CBorder::GetLayoutRoundedThickness).
            double scaleFactor = 1.0;  // Assuming a 1.0 scale factor when no XamlRoot is available at the moment.
            if (auto const& xamlRoot = progressBar.XamlRoot())
            {
                scaleFactor = xamlRoot.RasterizationScale();
            }
            const double startBorder = isVertical ? borderThickness.Top : borderThickness.Left;
            const double endBorder = isVertical ? borderThickness.Bottom : borderThickness.Right;
            const double roundedBorderLength = progressBar.UseLayoutRounding() ?
                (LayoutRound(startBorder, scaleFactor) + LayoutRound(endBorder, scaleFactor)) :
                (startBorder + endBorder);

            const double paddingLength = isVertical ? (padding.Top + padding.Bottom) : (padding.Left + padding.Right);
            const double paddingAndBorderLength = paddingLength + roundedBorderLength;
            const double maxIndicatorLength = std::max(progressBarLength - paddingAndBorderLength, 0.0);

            auto setIndicatorLength = [isVertical](const winrt::Rectangle& indicator, double length)
            {
                if (isVertical)
                {
                    indicator.Width(std::numeric_limits<double>::quiet_NaN());
                    indicator.Height(length);
                }
                else
                {
                    indicator.Height(std::numeric_limits<double>::quiet_NaN());
                    indicator.Width(length);
                }
            };

            // Adds "Updating" state in between to trigger RepositionThemeAnimation Visual Transition
            // in ProgressBar.xaml when reverting back to previous state
            if (ShowError())
            {
                winrt::VisualStateManager::GoToState(*this, isVertical ? s_UpdatingWithErrorVerticalStateName : s_UpdatingWithErrorStateName, true);
            }
            else
            {
                winrt::VisualStateManager::GoToState(*this, isVertical ? s_UpdatingVerticalStateName : s_UpdatingStateName, true);
            }

            if (IsIndeterminate())
            {
                setIndicatorLength(determinateProgressBarIndicator, 0);

                if (auto&& indeterminateProgressBarIndicator = m_indeterminateProgressBarIndicator.get())
                {
                    setIndicatorLength(indeterminateProgressBarIndicator, maxIndicatorLength * 0.4); // 40% of ProgressBar Length
                }

                if (auto&& indeterminateProgressBarIndicator2 = m_indeterminateProgressBarIndicator2.get())
                {
                    if (ShowPaused() || ShowError()) // If IndeterminatePaused or IndeterminateError
                    {
                        setIndicatorLength(indeterminateProgressBarIndicator2, maxIndicatorLength); // 100% of ProgressBar Length
                    }
                    else
                    {
                        setIndicatorLength(indeterminateProgressBarIndicator2, maxIndicatorLength * 0.6); // 60% of ProgressBar Length
                    }
                    
                }
            }
            else if (std::abs(maximum - minimum) > DBL_EPSILON)
            {
                const double increment = maxIndicatorLength / (maximum - minimum);
                const double indicatorLength = increment * (Value() - minimum);
                const double lengthDelta = indicatorLength - prevIndicatorLength;
                templateSettings->IndicatorLengthDelta(isVertical ? lengthDelta : -lengthDelta);
                setIndicatorLength(determinateProgressBarIndicator, indicatorLength);
            }
            else
            {
                setIndicatorLength(determinateProgressBarIndicator, 0); // Error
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

    const bool isVertical = Orientation() == winrt::Orientation::Vertical;
    const float primaryLength = isVertical ? height : width;
    const double direction = isVertical ? -1.0 : 1.0;

    const double indeterminateProgressBarIndicatorWidth = primaryLength * 0.4; // Indicator length at 40% of ProgressBar
    const double indeterminateProgressBarIndicatorWidth2 = primaryLength * 0.6; // Indicator length at 60% of ProgressBar

    templateSettings->ContainerAnimationStartPosition(indeterminateProgressBarIndicatorWidth * -1.0 * direction); // Position at -100%
    templateSettings->ContainerAnimationEndPosition(indeterminateProgressBarIndicatorWidth * 3.0 * direction); // Position at 300%

    templateSettings->Container2AnimationStartPosition(indeterminateProgressBarIndicatorWidth2 * -1.5 * direction); // Position at -150%
    templateSettings->Container2AnimationEndPosition(indeterminateProgressBarIndicatorWidth2 * 1.66 * direction); // Position at 166%

    templateSettings->ContainerAnimationMidPosition(0);

    const auto rectangle = [width, height, padding = Padding()]()
    {
        const auto returnValue = winrt::RectangleGeometry();
        returnValue.Rect({
            static_cast<float>(padding.Left),
            static_cast<float>(padding.Top),
            std::max(width - static_cast<float>(padding.Right + padding.Left), 0.0f),
            std::max(height - static_cast<float>(padding.Bottom + padding.Top), 0.0f)
            });
        return returnValue;
    }();

    templateSettings->ClipRect(rectangle);

    // TemplateSetting properties from WUXC for backwards compatibility.
    templateSettings->EllipseAnimationEndPosition((1.0 / 3.0) * primaryLength);
    templateSettings->EllipseAnimationWellPosition((2.0 / 3.0) * primaryLength);

    if (primaryLength <= 180.0)
    {
        // Small ellipse diameter and offset.
        templateSettings->EllipseDiameter(4.0);
        templateSettings->EllipseOffset(4.0);
    }
    else if (primaryLength <= 280.0)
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
