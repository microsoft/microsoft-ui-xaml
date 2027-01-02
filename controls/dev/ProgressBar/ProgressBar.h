// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "ProgressBarTemplateSettings.h"

#include "ProgressBar.g.h"
#include "ProgressBar.properties.h"

class ProgressBar :
    public ReferenceTracker<ProgressBar, winrt::implementation::ProgressBarT>,
    public ProgressBarProperties
{

public:
    ProgressBar();

    winrt::AutomationPeer OnCreateAutomationPeer();
    // IFrameworkElement
    void OnApplyTemplate();

    // Internal
    void OnIsIndeterminatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnShowErrorPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnShowPausedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

private:
    void OnIndicatorWidthComponentChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args);
    void OnVisibilityPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args);
    void OnForegroundPropertyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args);

    void SetProgressBarIndicatorWidth();
    void UpdateStates();
    void GoToStatusState(const wstring_view& stateName, const wstring_view& fillStateName);
    void UpdateWidthBasedTemplateSettings();
    void OnSizeChanged(const winrt::IInspectable&, const winrt::IInspectable&);

    winrt::Grid::Loaded_revoker m_layoutRootLoadedRevoker{};
    winrt::Rectangle::Loaded_revoker m_progressBarIndicatorRevoker{};

    tracker_ref<winrt::Grid> m_layoutRoot{ this };
    tracker_ref<winrt::Rectangle> m_determinateProgressBarIndicator{ this };
    tracker_ref<winrt::Rectangle> m_indeterminateProgressBarIndicator{ this };
    tracker_ref<winrt::Rectangle> m_indeterminateProgressBarIndicator2{ this };

    bool m_isFillStateActive{ false };

    static constexpr wstring_view s_LayoutRootName{ L"LayoutRoot" };
    static constexpr wstring_view s_DeterminateProgressBarIndicatorName{ L"DeterminateProgressBarIndicator" };
    static constexpr wstring_view s_IndeterminateProgressBarIndicatorName{ L"IndeterminateProgressBarIndicator" };
    static constexpr wstring_view s_IndeterminateProgressBarIndicator2Name{ L"IndeterminateProgressBarIndicator2" };
    static constexpr wstring_view s_ErrorStateName{ L"Error" };
    static constexpr wstring_view s_ErrorFillStateName{ L"ErrorFill" };
    static constexpr wstring_view s_PausedStateName{ L"Paused" };
    static constexpr wstring_view s_PausedFillStateName{ L"PausedFill" };
    static constexpr wstring_view s_IndeterminateStateName{ L"Indeterminate" };
    static constexpr wstring_view s_IndeterminateErrorStateName{ L"IndeterminateError" };
    static constexpr wstring_view s_IndeterminateErrorFillStateName{ L"IndeterminateErrorFill" };
    static constexpr wstring_view s_IndeterminatePausedStateName{ L"IndeterminatePaused" };
    static constexpr wstring_view s_IndeterminatePausedFillStateName{ L"IndeterminatePausedFill" };
    static constexpr wstring_view s_DeterminateStateName{ L"Determinate" };
    static constexpr wstring_view s_UpdatingStateName{ L"Updating" };
    static constexpr wstring_view s_UpdatingWithErrorStateName{ L"UpdatingError" };
};
