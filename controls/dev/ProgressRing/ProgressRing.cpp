// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ProgressRing.h"
#include "ProgressRingAutomationPeer.h"
#include "RuntimeProfiler.h"
#include "ResourceAccessor.h"
#include "math.h"

static constexpr wstring_view s_LayoutRootName{ L"LayoutRoot"sv };
static constexpr wstring_view s_LottiePlayerName{ L"LottiePlayer"sv };
static constexpr wstring_view s_DefaultForegroundThemeResourceName{ L"SystemControlHighlightAccentBrush"sv };
static constexpr wstring_view s_DefaultBackgroundThemeResourceName{ L"SystemControlBackgroundBaseLowBrush"sv };
static constexpr wstring_view s_ForegroundName{ L"Foreground"sv };
static constexpr wstring_view s_BackgroundName{ L"Background"sv };
static constexpr wstring_view s_ActiveStateName{ L"Active"sv };
static constexpr wstring_view s_DeterminateActiveStateName{ L"DeterminateActive"sv };
static constexpr wstring_view s_InactiveStateName{ L"Inactive"sv };

ProgressRing::ProgressRing()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_ProgressRing);

    SetDefaultStyleKey(this);

    RegisterPropertyChangedCallback(winrt::Control::ForegroundProperty(), { this, &ProgressRing::OnForegroundPropertyChanged });
    RegisterPropertyChangedCallback(winrt::Control::BackgroundProperty(), { this, &ProgressRing::OnBackgroundPropertyChanged });
    
    SetValue(s_TemplateSettingsProperty, winrt::make<::ProgressRingTemplateSettings>());

    SizeChanged({ this, &ProgressRing::OnSizeChanged });
    Loaded({ this, &ProgressRing::OnLoaded });
}

winrt::AutomationPeer ProgressRing::OnCreateAutomationPeer()
{
    return winrt::make<ProgressRingAutomationPeer>(*this);
}

void ProgressRing::OnApplyTemplate()
{
    m_defaultSource = {};
    winrt::IControlProtected controlProtected{ *this };

    m_layoutRoot.set(GetTemplateChildT<winrt::Grid>(s_LayoutRootName, controlProtected));
    m_player.set(GetTemplateChildT<winrt::AnimatedVisualPlayer>(s_LottiePlayerName, controlProtected));

    SetAnimatedVisualPlayerSource();
    UpdateLottieProgress();
    UpdateStates();
}

void ProgressRing::OnDeterminateSourcePropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    SetAnimatedVisualPlayerSource();
}

void ProgressRing::OnIndeterminateSourcePropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    SetAnimatedVisualPlayerSource();
}

void ProgressRing::OnSizeChanged(const winrt::IInspectable&, const winrt::IInspectable&)
{
    ApplyTemplateSettings();
}

void ProgressRing::OnLoaded(const winrt::IInspectable&, const winrt::IInspectable&)
{
    UpdateStates();
}

void ProgressRing::OnForegroundPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    if (const auto foreground = Foreground().try_as<winrt::SolidColorBrush>())
    {
        m_foregroundColorPropertyChangedRevoker = RegisterPropertyChanged(foreground, winrt::SolidColorBrush::ColorProperty(), { this, &ProgressRing::OnForegroundColorPropertyChanged });
    }

    OnForegroundColorPropertyChanged(nullptr, nullptr);
}

void ProgressRing::OnForegroundColorPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    if (auto&& player = m_player.get())
    {
        if (auto const progressRingAnimation = player.Source())
        {
            if (IsIndeterminate())
            {
                if (!IndeterminateSource())
                {
                    SetLottieForegroundColor(progressRingAnimation);
                }
            }
            else
            {
                if (!DeterminateSource())
                {
                    SetLottieForegroundColor(progressRingAnimation);
                }
            }
        }
    }
}

void ProgressRing::OnBackgroundPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    if (const auto background = Background().try_as<winrt::SolidColorBrush>())
    {
        m_backgroundColorPropertyChangedRevoker = RegisterPropertyChanged(background, winrt::SolidColorBrush::ColorProperty(), { this, &ProgressRing::OnBackgroundColorPropertyChanged });
    }

    OnBackgroundColorPropertyChanged(nullptr, nullptr);
}

void ProgressRing::OnBackgroundColorPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&)
{
    if (auto&& player = m_player.get())
    {
        if (auto const progressRingAnimation = player.Source())
        {
            if (IsIndeterminate())
            {
                if (!IndeterminateSource())
                {
                    SetLottieBackgroundColor(progressRingAnimation);
                }
            }
            else
            {
                if (!DeterminateSource())
                {
                    SetLottieBackgroundColor(progressRingAnimation);
                }
            }
        }
    }
}

void ProgressRing::OnIsActivePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateStates();
}

void ProgressRing::OnIsIndeterminatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    UpdateStates();
}


void ProgressRing::OnValuePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (!m_rangeBasePropertyUpdating)
    {
        {
            auto scopeGuard = gsl::finally([this]()
                {
                    m_rangeBasePropertyUpdating = false;
                });
            m_rangeBasePropertyUpdating = true;

            CoerceValue();

            if (!IsIndeterminate())
            {
                UpdateLottieProgress();
            }
        }

        RaiseValuePropertyChangedEvent(unbox_value<double>(args.OldValue()));
    }
}

void ProgressRing::OnMaximumPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (!m_rangeBasePropertyUpdating)
    {
        const double oldValue = Value();
        {
            auto scopeGuard = gsl::finally([this]()
                {
                    m_rangeBasePropertyUpdating = false;
                });
            m_rangeBasePropertyUpdating = true;

            CoerceMinimum();
            CoerceValue();

            if (!IsIndeterminate())
            {
                UpdateLottieProgress();
            }
        }

        RaiseValuePropertyChangedEvent(oldValue);
    }
}

void ProgressRing::OnMinimumPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (!m_rangeBasePropertyUpdating)
    {
        const double oldValue = Value();
        {
            auto scopeGuard = gsl::finally([this]()
                {
                    m_rangeBasePropertyUpdating = false;
                });
            m_rangeBasePropertyUpdating = true;

            CoerceMaximum();
            CoerceValue();

            if (!IsIndeterminate())
            {
                UpdateLottieProgress();
            }
        }

        RaiseValuePropertyChangedEvent(oldValue);
    }
}

void ProgressRing::SetAnimatedVisualPlayerSource()
{
    if (auto&& player = m_player.get())
    {
        if (IsIndeterminate())
        {
            // Check if custom indeterminate animation source is set.
            if (!IndeterminateSource())
            {
                const auto defaultSource = m_defaultSource.get();
                if (!defaultSource || !m_defaultSourceIsIndeterminate || defaultSource != player.Source())
                {
                    const auto source = winrt::make<AnimatedVisuals::ProgressRingIndeterminate>();
                    m_defaultSource = winrt::make_weak(source);
                    m_defaultSourceIsIndeterminate = true;
                    player.Source(source);
                }

                if (const auto progressRingAnimation = player.Source())
                {
                    SetLottieForegroundColor(progressRingAnimation);
                    SetLottieBackgroundColor(progressRingAnimation);
                }
            }
            else
            {
                // Set custom indeterminate animation source.
                m_defaultSource = {};
                player.Source(IndeterminateSource());
            }
        }
        else
        {
            // Check if custom determinate animation source is set.
            if (!DeterminateSource())
            {
                const auto defaultSource = m_defaultSource.get();
                if (!defaultSource || m_defaultSourceIsIndeterminate || defaultSource != player.Source())
                {
                    const auto source = winrt::make<AnimatedVisuals::ProgressRingDeterminate>();
                    m_defaultSource = winrt::make_weak(source);
                    m_defaultSourceIsIndeterminate = false;
                    player.Source(source);
                }

                if (const auto progressRingAnimation = player.Source())
                {
                    SetLottieForegroundColor(progressRingAnimation);
                    SetLottieBackgroundColor(progressRingAnimation);
                }
            }
            else
            {
                // Set custom determinate animation source.
                m_defaultSource = {};
                player.Source(DeterminateSource());
            }
        }      
    }
}

void ProgressRing::SetLottieForegroundColor(const winrt::IAnimatedVisualSource animatedVisualSource)
{
    const auto compositor = winrt::CompositionTarget::GetCompositorForCurrentThread();

    const auto foregroundColor = [foreground = Foreground().try_as<winrt::SolidColorBrush>()]()
    {
        if (foreground)
        {
            return foreground.Color();
        }
        else
        {
            // Default color fallback if Foreground() Brush does not contain SolidColorBrush with Color property.
            return SharedHelpers::FindInApplicationResources(s_DefaultForegroundThemeResourceName).as<winrt::SolidColorBrush>().Color();
        }
    }();

    GetLottieThemeProperties(animatedVisualSource, compositor).InsertVector4(
        s_ForegroundName,
        SharedHelpers::RgbaColor(foregroundColor));
}

void ProgressRing::SetLottieBackgroundColor(const winrt::IAnimatedVisualSource animatedVisualSource)
{
    const auto compositor = winrt::CompositionTarget::GetCompositorForCurrentThread();

    const auto backgroundColor = [background = Background().try_as<winrt::SolidColorBrush>()]()
    {
        if (background)
        {
            return background.Color();
        }
        else
        {
             //Default color fallback if Background() Brush does not contain SolidColorBrush with Color property.
            return SharedHelpers::FindInApplicationResources(s_DefaultBackgroundThemeResourceName).as<winrt::SolidColorBrush>().Color();
        }
    }();

    GetLottieThemeProperties(animatedVisualSource, compositor).InsertVector4(
        s_BackgroundName,
        SharedHelpers::RgbaColor(backgroundColor));
}

winrt::CompositionPropertySet ProgressRing::GetLottieThemeProperties(
    const winrt::IAnimatedVisualSource& animatedVisualSource,
    const winrt::Compositor& compositor)
{
    if (IsIndeterminate())
    {
        return winrt::get_self<AnimatedVisuals::ProgressRingIndeterminate>(animatedVisualSource)->GetThemeProperties(compositor);
    }

    return winrt::get_self<AnimatedVisuals::ProgressRingDeterminate>(animatedVisualSource)->GetThemeProperties(compositor);
}

void ProgressRing::UpdateLottieProgress()
{
    if (auto&& player = m_player.get())
    {
        const double value = Value();
        const double min = Minimum();
        const double range = Maximum() - min;
        const double fromProgress = (m_oldValue - min) / range;
        const double toProgress = (value - min) / range;
        if (fromProgress < toProgress)
        {
            const auto _ = player.PlayAsync(fromProgress, toProgress, false);
        }
        else
        {
            player.SetProgress(toProgress);
        }

        m_oldValue = value;
    }
}

void ProgressRing::RaiseValuePropertyChangedEvent(double oldValue)
{
    if (!m_raisingValueEvent && m_pendingValueEventQueued)
    {
        oldValue = m_pendingValueEventOldValue;
        m_pendingValueEventQueued = false;
    }

    // An indeterminate ring has no value to tell, and an inactive one is hidden from screen readers, see UpdateStates.
    const auto hasNewValue = [this, &oldValue]()
    {
        const double value = Value();
        return value != oldValue && !(std::isnan(value) && std::isnan(oldValue)) && !IsIndeterminate() && IsActive();
    };

    if (!m_raisingValueEvent && hasNewValue() && winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::PropertyChanged))
    {
        auto scopeGuard = gsl::finally([this]()
            {
                m_raisingValueEvent = false;
            });
        m_raisingValueEvent = true;

        // An app's own peer can change the ring in here. m_rangeBasePropertyUpdating is off by now, so that the ring checks and
        // draws such a change. Keep synchronous retries bounded at two rounds, and if another value change happened during the
        // second raise, defer a single pending notification to the dispatcher queue so finite chains are not dropped.
        bool stoppedEarly = false;
        for (int i = 0; i < 2 && hasNewValue(); i++)
        {
            // The peer can also hide the value. UI Automation can deliver the event anyway, so ask first.
            const auto peer = winrt::FrameworkElementAutomationPeer::FromElement(*this);
            const bool offersValue = peer && peer.GetPattern(winrt::PatternInterface::RangeValue);
            if (!offersValue || !hasNewValue())
            {
                stoppedEarly = true;
                break;
            }

            const double newValue = Value();
            peer.RaisePropertyChangedEvent(
                winrt::RangeValuePatternIdentifiers::ValueProperty(),
                box_value(oldValue),
                box_value(newValue));
            oldValue = newValue;
        }

        if (!stoppedEarly && hasNewValue() && !m_pendingValueEventQueued)
        {
            if (const auto dispatcherQueue = DispatcherQueue())
            {
                m_pendingValueEventQueued = true;
                m_pendingValueEventOldValue = oldValue;
                if (!dispatcherQueue.TryEnqueue([weakThis = winrt::make_weak(static_cast<winrt::ProgressRing>(*this))]()
                    {
                        if (const auto strongThis = weakThis.get())
                        {
                            auto const impl = winrt::get_self<ProgressRing>(strongThis);
                            if (impl->m_pendingValueEventQueued)
                            {
                                impl->m_pendingValueEventQueued = false;
                                impl->RaiseValuePropertyChangedEvent(impl->m_pendingValueEventOldValue);
                            }
                        }
                    }))
                {
                    m_pendingValueEventQueued = false;
                }
            }
        }
    }
}

void ProgressRing::UpdateStates()
{
    if (IsActive())
    {
        if (IsIndeterminate())
        {
            winrt::VisualStateManager::GoToState(*this, s_ActiveStateName, true);

            // Swap player source to indeterminate.
            SetAnimatedVisualPlayerSource();

            if (auto&& player = m_player.get())
            {
                const auto _ = player.PlayAsync(0, 1, true);
            }
        }
        else
        {
            winrt::VisualStateManager::GoToState(*this, s_DeterminateActiveStateName, true);

            // Swap player source to determinate.
            SetAnimatedVisualPlayerSource();
            UpdateLottieProgress();
        }
        winrt::AutomationProperties::SetAccessibilityView(*this, winrt::AccessibilityView::Content);
    }
    else
    {
        winrt::VisualStateManager::GoToState(*this, s_InactiveStateName, true);

        if (auto&& player = m_player.get())
        {
            player.Stop();
        }

        winrt::AutomationProperties::SetAccessibilityView(*this, winrt::AccessibilityView::Raw);
    }
}

void ProgressRing::ApplyTemplateSettings()
{
    // TemplateSetting properties from WUXC for backwards compatibility.
    const auto templateSettings = winrt::get_self<::ProgressRingTemplateSettings>(TemplateSettings());

    const auto [width, diameterValue, anchorPoint] = [this]()
    {
        if (this->ActualWidth())
        {
            const float width = static_cast<float>(this->ActualWidth());

            const auto diameterAdditive = [width]()
            {
                if (width <= 40.0f)
                {
                    return 1.0f;
                }
                return 0.0f;
            }();

            const float diamaterValue = (width * 0.1f) + diameterAdditive;
            const float anchorPoint = (width * 0.5f) - diamaterValue;
            return std::make_tuple(width, diamaterValue, anchorPoint);
        }

        return std::make_tuple(0.0f, 0.0f, 0.0f);
    }();
  
    templateSettings->EllipseDiameter(diameterValue);

    const winrt::Thickness thicknessEllipseOffset = { 0, anchorPoint, 0, 0 };

    templateSettings->EllipseOffset(thicknessEllipseOffset);
    templateSettings->MaxSideLength(width);
}

void ProgressRing::CoerceMinimum()
{
    const auto max = Maximum();
    if (Minimum() > max)
    {
        Minimum(max);
    }
}

void ProgressRing::CoerceMaximum()
{
    const auto min = Minimum();
    if (Maximum() < min)
    {
        Maximum(min);
    }
}

void ProgressRing::CoerceValue()
{
    // Validate that the value is in bounds
    const auto value = Value();
    if (!std::isnan(value) && !IsInBounds(value))
    {
        // Coerce value to be within range
        const auto max = Maximum();
        if (value > max)
        {
            Value(max);
        }
        else
        {
            Value(Minimum());
        }
    }
}

bool ProgressRing::IsInBounds(double value)
{
    return (value >= Minimum() && value <= Maximum());
}
