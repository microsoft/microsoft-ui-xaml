// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "GridSplitter.g.h"
#include "GridSplitter.properties.h"

constexpr double c_defaultDragIncrement{ 1.0 };
constexpr double c_defaultKeyboardIncrement{ 10.0 };

class GridSplitter :
    public ReferenceTracker<GridSplitter, winrt::implementation::GridSplitterT>,
    public GridSplitterProperties
{
public:
    GridSplitter();
    ~GridSplitter() = default;

    void OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

    // IControl overrides
    void OnApplyTemplate();
    void OnPointerEntered(winrt::PointerRoutedEventArgs const& args);
    void OnPointerExited(winrt::PointerRoutedEventArgs const& args);
    void OnPointerPressed(winrt::PointerRoutedEventArgs const& args);
    void OnPointerReleased(winrt::PointerRoutedEventArgs const& args);
    void OnPointerCaptureLost(winrt::PointerRoutedEventArgs const& args);
    void OnPointerCanceled(winrt::PointerRoutedEventArgs const& args);
    void OnManipulationStarting(winrt::ManipulationStartingRoutedEventArgs const& args);
    void OnManipulationStarted(winrt::ManipulationStartedRoutedEventArgs const& args);
    void OnManipulationDelta(winrt::ManipulationDeltaRoutedEventArgs const& args);
    void OnManipulationCompleted(winrt::ManipulationCompletedRoutedEventArgs const& args);
    void OnKeyDown(winrt::KeyRoutedEventArgs const& args);

private:
    struct ResizeData
    {
        winrt::Grid parentGrid{ nullptr };
        winrt::GridResizeDirection direction{ winrt::GridResizeDirection::Columns };
        uint32_t definition1Index{ 0 };
        uint32_t definition2Index{ 0 };
        double definition1OriginalActualLength{ 0.0 };
        double definition2OriginalActualLength{ 0.0 };
        winrt::GridLength definition1OriginalLength{};
        winrt::GridLength definition2OriginalLength{};
        double minDelta{ 0.0 };
        double maxDelta{ 0.0 };
        double lastAppliedDelta{ 0.0 };
    };

    winrt::GridResizeDirection ResolveResizeDirection();
    winrt::GridResizeBehavior ResolveResizeBehavior(winrt::GridResizeDirection direction);
    bool TryInitializeResizeData(ResizeData& data);
    bool ApplyResizeDelta(ResizeData& data, double delta);
    bool ApplyKeyboardResize(double delta);

    void UpdateVisualState();
    void UpdateOrientationVisualState();
    void UpdateResizeCursor();
    void UpdateManipulationMode();

    void OnLoaded(const winrt::IInspectable& sender, const winrt::RoutedEventArgs& args);
    void OnUnloaded(const winrt::IInspectable& sender, const winrt::RoutedEventArgs& args);
    void OnSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args);
    void OnIsEnabledChanged(const winrt::IInspectable& sender, const winrt::DependencyPropertyChangedEventArgs& args);

    double EffectiveDragIncrement();
    double EffectiveKeyboardIncrement();
    void EndDrag();
    void ReleaseCapturedPointer() noexcept;

    bool m_templateApplied{ false };
    bool m_isPointerOver{ false };
    bool m_isDragging{ false };
    bool m_hasActiveResizeData{ false };
    ResizeData m_resizeData{};

    winrt::Pointer m_capturedPointer{ nullptr };
    uint32_t m_capturedPointerId{ 0 };
};
