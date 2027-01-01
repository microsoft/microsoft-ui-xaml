// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "DisplayRegionHelper.h"

#include "TwoPaneView.g.h"
#include "TwoPaneView.properties.h"

static constexpr double c_defaultMinWideModeWidth{ 641.0 };
static constexpr double c_defaultMinTallModeHeight{ 641.0 };

static constexpr winrt::GridLength c_pane1LengthDefault{ 1, winrt::GridUnitType::Auto };
static constexpr winrt::GridLength c_pane2LengthDefault{ 1, winrt::GridUnitType::Star };

// Allows one switch and back before a layout pass is treated as alternating between modes.
static constexpr int c_maxSizeChangeModeSwitches{ 2 };

// Bounds the count restarts, in case ModeChanged changes a sizing input on every switch.
static constexpr int c_maxModeSwitchCountRestarts{ 8 };

enum class ViewMode
{
    Pane1Only,
    Pane2Only,
    LeftRight,
    RightLeft,
    TopBottom,
    BottomTop,
    None
};

class TwoPaneView :
    public ReferenceTracker<TwoPaneView, winrt::implementation::TwoPaneViewT>,
    public TwoPaneViewProperties
{
public:
    TwoPaneView();

    // IFrameworkElement
    void OnApplyTemplate();
    winrt::Size MeasureOverride(winrt::Size const& availableSize);


    void OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args);

private:
    void SetScrollViewerProperties(std::wstring_view const& scrollViewerName, winrt::Control::Loaded_revoker& revoker);
    void OnScrollViewerLoaded(const winrt::IInspectable& sender, const winrt::RoutedEventArgs& args);

    void OnSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args);
    void OnXamlRootChanged(const winrt::IInspectable& sender, const winrt::Microsoft::UI::Xaml::XamlRootChangedEventArgs& args);
    void OnSizeConstraintChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& property);

    bool IsActualSizeWithinConstraints();
    void RestartModeSwitchCount();
    void QueueModeSwitchCountReset();
    void ResetModeSwitchCount();

    void UpdateRowsColumns(ViewMode newMode, DisplayRegionHelperInfo info, winrt::Rect rcControl);
    void UpdateMode(bool isSizeChange = false);

    winrt::Rect GetControlRect();
    bool IsInMultipleRegions(DisplayRegionHelperInfo info, winrt::Rect rcControl);

    ViewMode m_currentMode { ViewMode::None } ;

    bool m_loaded { false };

    // Mode switches made by SizeChanged since layout last settled or a sizing input changed.
    int m_sizeChangeModeSwitches { 0 };
    int m_modeSwitchCountRestarts { 0 };
    bool m_isModeSwitchCountResetQueued { false };
    bool m_hasNewSizingInput { false };
    bool m_hasSuppressedExternalSwitch { false };
    bool m_isReevaluatingSuppressedSwitch { false };
    // A split was suppressed and none has been applied since.
    bool m_isSplitSuppressed { false };
    winrt::Size m_lastAvailableSize{};

    winrt::Control::Loaded_revoker m_pane1LoadedRevoker{};
    winrt::Control::Loaded_revoker m_pane2LoadedRevoker{};

    tracker_ref<winrt::ColumnDefinition> m_columnLeft{ this };
    tracker_ref<winrt::ColumnDefinition> m_columnMiddle{ this };
    tracker_ref<winrt::ColumnDefinition> m_columnRight{ this };
    tracker_ref<winrt::RowDefinition> m_rowTop{ this };
    tracker_ref<winrt::RowDefinition> m_rowMiddle{ this };
    tracker_ref<winrt::RowDefinition> m_rowBottom{ this };
    winrt::IXamlRoot::Changed_revoker m_xamlRootChangedRevoker{};

};
