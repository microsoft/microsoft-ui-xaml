// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "AnimatedVisuals/ProgressRingIndeterminate.h"
#include "AnimatedVisuals/ProgressRingDeterminate.h"

#include "ProgressRingTemplateSettings.h"
#include "ProgressRing.g.h"
#include "ProgressRing.properties.h"

class ProgressRing :
    public ReferenceTracker<ProgressRing, winrt::implementation::ProgressRingT>,
    public ProgressRingProperties
{

public:
    ProgressRing();

    winrt::AutomationPeer OnCreateAutomationPeer();

    void OnApplyTemplate();

    void OnIsIndeterminatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnIsActivePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnDeterminateSourcePropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args);
    void OnIndeterminateSourcePropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args);
    void OnForegroundPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&);
    void OnForegroundColorPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&);
    void OnBackgroundPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&);
    void OnBackgroundColorPropertyChanged(const winrt::DependencyObject&, const winrt::DependencyProperty&);

    void OnValuePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnMaximumPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnMinimumPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

private:
    void SetAnimatedVisualPlayerSource();
    void SetLottieForegroundColor(const winrt::IAnimatedVisualSource);
    void SetLottieBackgroundColor(const winrt::IAnimatedVisualSource);
    winrt::CompositionPropertySet GetLottieThemeProperties(
        const winrt::IAnimatedVisualSource& animatedVisualSource,
        const winrt::Compositor& compositor);
    void OnSizeChanged(const winrt::IInspectable&, const winrt::IInspectable&);
    void OnLoaded(const winrt::IInspectable&, const winrt::IInspectable&);
    void UpdateStates();
    void ApplyTemplateSettings();
    void UpdateLottieProgress();
    void RaiseValuePropertyChangedEvent(double oldValue);

    void CoerceMinimum();
    void CoerceMaximum();
    void CoerceValue();
    bool IsInBounds(double value);

    tracker_ref<winrt::Grid> m_layoutRoot{ this };
    tracker_ref<winrt::AnimatedVisualPlayer> m_player{ this };
    // Both generated defaults expose the same interface; track our source's identity and creation mode.
    winrt::weak_ref<winrt::IAnimatedVisualSource> m_defaultSource{};
    bool m_defaultSourceIsIndeterminate{ true };

    PropertyChanged_revoker m_foregroundColorPropertyChangedRevoker{};
    PropertyChanged_revoker m_backgroundColorPropertyChangedRevoker{};

    double m_oldValue{ 0 };
    double m_pendingValueEventOldValue{ 0 };
    bool m_rangeBasePropertyUpdating{ false };
    bool m_raisingValueEvent{ false };
    bool m_pendingValueEventQueued{ false };
};
