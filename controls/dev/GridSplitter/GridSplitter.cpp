// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "GridSplitter.h"
#include "RuntimeProfiler.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
    double SnapToIncrement(double value, double increment)
    {
        if (increment <= 0.0 || !std::isfinite(increment))
        {
            return value;
        }
        return std::round(value / increment) * increment;
    }

    double ClampDouble(double value, double minValue, double maxValue)
    {
        if (minValue > maxValue)
        {
            return 0.0;
        }
        return std::max(minValue, std::min(value, maxValue));
    }
}

GridSplitter::GridSplitter()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_GridSplitter);

    SetDefaultStyleKey(this);
    UpdateManipulationMode();

    Loaded({ this, &GridSplitter::OnLoaded });
    Unloaded({ this, &GridSplitter::OnUnloaded });
    SizeChanged({ this, &GridSplitter::OnSizeChanged });
    IsEnabledChanged({ this, &GridSplitter::OnIsEnabledChanged });
}

void GridSplitter::OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    auto const property = args.Property();

    if (property == s_ResizeDirectionProperty || property == s_ResizeBehaviorProperty)
    {
        UpdateManipulationMode();
        UpdateOrientationVisualState();
        UpdateResizeCursor();
    }
}

void GridSplitter::OnApplyTemplate()
{
    __super::OnApplyTemplate();
    m_templateApplied = true;
    UpdateManipulationMode();
    UpdateOrientationVisualState();
    UpdateVisualState();
    UpdateResizeCursor();
}

void GridSplitter::OnLoaded(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    UpdateManipulationMode();
    UpdateOrientationVisualState();
    UpdateResizeCursor();
}

void GridSplitter::OnUnloaded(const winrt::IInspectable&, const winrt::RoutedEventArgs&)
{
    if (IsLoaded())
    {
        return;
    }

    m_isPointerOver = false;
    EndDrag();
    ReleaseCapturedPointer();
}

void GridSplitter::OnSizeChanged(const winrt::IInspectable&, const winrt::SizeChangedEventArgs&)
{
    if (ResizeDirection() == winrt::GridResizeDirection::Auto)
    {
        UpdateManipulationMode();
        UpdateOrientationVisualState();
        UpdateResizeCursor();
    }
}

void GridSplitter::OnIsEnabledChanged(const winrt::IInspectable&, const winrt::DependencyPropertyChangedEventArgs&)
{
    if (!IsEnabled())
    {
        EndDrag();
        ReleaseCapturedPointer();
    }
    UpdateVisualState();
    UpdateResizeCursor();
}

void GridSplitter::OnPointerEntered(winrt::PointerRoutedEventArgs const& args)
{
    __super::OnPointerEntered(args);
    m_isPointerOver = true;
    UpdateResizeCursor();
    UpdateVisualState();
}

void GridSplitter::OnPointerExited(winrt::PointerRoutedEventArgs const& args)
{
    __super::OnPointerExited(args);
    m_isPointerOver = false;
    UpdateVisualState();
}

void GridSplitter::OnPointerPressed(winrt::PointerRoutedEventArgs const& args)
{
    __super::OnPointerPressed(args);

    if (!IsEnabled())
    {
        return;
    }

    auto const pointer = args.Pointer();
    if (pointer.PointerDeviceType() == winrt::PointerDeviceType::Mouse)
    {
        auto const point = args.GetCurrentPoint(*this);
        if (!point.Properties().IsLeftButtonPressed())
        {
            return;
        }

        if (CapturePointer(pointer))
        {
            m_capturedPointer = pointer;
            m_capturedPointerId = pointer.PointerId();
        }
    }

    Focus(winrt::FocusState::Pointer);
    args.Handled(true);
}

void GridSplitter::OnPointerReleased(winrt::PointerRoutedEventArgs const& args)
{
    __super::OnPointerReleased(args);

    if (m_capturedPointer && args.Pointer().PointerId() == m_capturedPointerId)
    {
        ReleaseCapturedPointer();
    }
}

void GridSplitter::OnPointerCaptureLost(winrt::PointerRoutedEventArgs const& args)
{
    __super::OnPointerCaptureLost(args);

    if (m_capturedPointer && args.Pointer().PointerId() == m_capturedPointerId)
    {
        m_capturedPointer = nullptr;
        m_capturedPointerId = 0;
    }
}

void GridSplitter::OnPointerCanceled(winrt::PointerRoutedEventArgs const& args)
{
    __super::OnPointerCanceled(args);

    if (m_capturedPointer && args.Pointer().PointerId() == m_capturedPointerId)
    {
        ReleaseCapturedPointer();
    }
    EndDrag();
}

void GridSplitter::OnManipulationStarting(winrt::ManipulationStartingRoutedEventArgs const& args)
{
    __super::OnManipulationStarting(args);

    winrt::UIElement container{ nullptr };
    if (auto const parentGrid = Parent().try_as<winrt::Grid>())
    {
        container = parentGrid;
    }
    else if (auto const xamlRoot = XamlRoot())
    {
        container = xamlRoot.Content();
    }

    if (container)
    {
        args.Container(container);
    }
}

void GridSplitter::OnManipulationStarted(winrt::ManipulationStartedRoutedEventArgs const& args)
{
    __super::OnManipulationStarted(args);

    if (!IsEnabled())
    {
        return;
    }

    m_hasActiveResizeData = TryInitializeResizeData(m_resizeData);
    m_isDragging = m_hasActiveResizeData;
    UpdateVisualState();
    args.Handled(true);
}

void GridSplitter::OnManipulationDelta(winrt::ManipulationDeltaRoutedEventArgs const& args)
{
    __super::OnManipulationDelta(args);

    if (!m_isDragging || !m_hasActiveResizeData)
    {
        return;
    }

    auto const translation = args.Cumulative().Translation;
    double rawDelta = m_resizeData.direction == winrt::GridResizeDirection::Columns
        ? static_cast<double>(translation.X)
        : static_cast<double>(translation.Y);

    if (m_resizeData.direction == winrt::GridResizeDirection::Columns &&
        FlowDirection() == winrt::FlowDirection::RightToLeft)
    {
        rawDelta = -rawDelta;
    }

    double const snappedDelta = SnapToIncrement(rawDelta, EffectiveDragIncrement());
    ApplyResizeDelta(m_resizeData, snappedDelta);
    args.Handled(true);
}

void GridSplitter::OnManipulationCompleted(winrt::ManipulationCompletedRoutedEventArgs const& args)
{
    __super::OnManipulationCompleted(args);

    EndDrag();
    ReleaseCapturedPointer();
    args.Handled(true);
}

void GridSplitter::OnKeyDown(winrt::KeyRoutedEventArgs const& args)
{
    __super::OnKeyDown(args);

    if (!IsEnabled() || args.Handled())
    {
        return;
    }

    auto const direction = ResolveResizeDirection();
    double const step = EffectiveKeyboardIncrement();
    bool handled = false;

    if (direction == winrt::GridResizeDirection::Columns)
    {
        const bool isRtl = FlowDirection() == winrt::FlowDirection::RightToLeft;
        if (args.Key() == winrt::VirtualKey::Left)
        {
            handled = ApplyKeyboardResize(isRtl ? step : -step);
        }
        else if (args.Key() == winrt::VirtualKey::Right)
        {
            handled = ApplyKeyboardResize(isRtl ? -step : step);
        }
    }
    else
    {
        if (args.Key() == winrt::VirtualKey::Up)
        {
            handled = ApplyKeyboardResize(-step);
        }
        else if (args.Key() == winrt::VirtualKey::Down)
        {
            handled = ApplyKeyboardResize(step);
        }
    }

    if (handled)
    {
        args.Handled(true);
    }
}

winrt::GridResizeDirection GridSplitter::ResolveResizeDirection()
{
    auto const direction = ResizeDirection();
    if (direction != winrt::GridResizeDirection::Auto)
    {
        return direction;
    }

    if (HorizontalAlignment() != winrt::HorizontalAlignment::Stretch)
    {
        return winrt::GridResizeDirection::Columns;
    }
    if (VerticalAlignment() != winrt::VerticalAlignment::Stretch)
    {
        return winrt::GridResizeDirection::Rows;
    }
    if (ActualWidth() <= ActualHeight())
    {
        return winrt::GridResizeDirection::Columns;
    }
    return winrt::GridResizeDirection::Rows;
}

winrt::GridResizeBehavior GridSplitter::ResolveResizeBehavior(winrt::GridResizeDirection direction)
{
    auto const behavior = ResizeBehavior();
    if (behavior != winrt::GridResizeBehavior::BasedOnAlignment)
    {
        return behavior;
    }

    if (direction == winrt::GridResizeDirection::Columns)
    {
        switch (HorizontalAlignment())
        {
        case winrt::HorizontalAlignment::Left:
            return winrt::GridResizeBehavior::PreviousAndCurrent;
        case winrt::HorizontalAlignment::Right:
            return winrt::GridResizeBehavior::CurrentAndNext;
        default:
            return winrt::GridResizeBehavior::PreviousAndNext;
        }
    }
    else
    {
        switch (VerticalAlignment())
        {
        case winrt::VerticalAlignment::Top:
            return winrt::GridResizeBehavior::PreviousAndCurrent;
        case winrt::VerticalAlignment::Bottom:
            return winrt::GridResizeBehavior::CurrentAndNext;
        default:
            return winrt::GridResizeBehavior::PreviousAndNext;
        }
    }
}

bool GridSplitter::TryInitializeResizeData(ResizeData& data)
{
    data = {};

    auto const parentGrid = Parent().try_as<winrt::Grid>();
    if (!parentGrid)
    {
        return false;
    }

    auto const direction = ResolveResizeDirection();
    auto const behavior = ResolveResizeBehavior(direction);

    int32_t currentIndex = 0;
    int32_t span = 1;
    uint32_t definitionCount = 0;

    if (direction == winrt::GridResizeDirection::Columns)
    {
        currentIndex = winrt::Grid::GetColumn(*this);
        span = std::max(1, winrt::Grid::GetColumnSpan(*this));
        definitionCount = parentGrid.ColumnDefinitions().Size();
    }
    else
    {
        currentIndex = winrt::Grid::GetRow(*this);
        span = std::max(1, winrt::Grid::GetRowSpan(*this));
        definitionCount = parentGrid.RowDefinitions().Size();
    }

    int32_t index1 = -1;
    int32_t index2 = -1;

    switch (behavior)
    {
    case winrt::GridResizeBehavior::CurrentAndNext:
        index1 = currentIndex;
        index2 = currentIndex + span;
        break;
    case winrt::GridResizeBehavior::PreviousAndCurrent:
        index1 = currentIndex - 1;
        index2 = currentIndex;
        break;
    case winrt::GridResizeBehavior::PreviousAndNext:
    default:
        index1 = currentIndex - 1;
        index2 = currentIndex + span;
        break;
    }

    if (index1 < 0 || index2 < 0 ||
        static_cast<uint32_t>(index1) >= definitionCount ||
        static_cast<uint32_t>(index2) >= definitionCount ||
        index1 == index2)
    {
        return false;
    }

    data.parentGrid = parentGrid;
    data.direction = direction;
    data.definition1Index = static_cast<uint32_t>(index1);
    data.definition2Index = static_cast<uint32_t>(index2);

    double min1 = 0.0;
    double max1 = std::numeric_limits<double>::infinity();
    double min2 = 0.0;
    double max2 = std::numeric_limits<double>::infinity();

    if (direction == winrt::GridResizeDirection::Columns)
    {
        auto const columns = parentGrid.ColumnDefinitions();
        auto const col1 = columns.GetAt(data.definition1Index);
        auto const col2 = columns.GetAt(data.definition2Index);

        data.definition1OriginalActualLength = col1.ActualWidth();
        data.definition2OriginalActualLength = col2.ActualWidth();
        data.definition1OriginalLength = col1.Width();
        data.definition2OriginalLength = col2.Width();

        min1 = col1.MinWidth();
        max1 = col1.MaxWidth();
        min2 = col2.MinWidth();
        max2 = col2.MaxWidth();
    }
    else
    {
        auto const rows = parentGrid.RowDefinitions();
        auto const row1 = rows.GetAt(data.definition1Index);
        auto const row2 = rows.GetAt(data.definition2Index);

        data.definition1OriginalActualLength = row1.ActualHeight();
        data.definition2OriginalActualLength = row2.ActualHeight();
        data.definition1OriginalLength = row1.Height();
        data.definition2OriginalLength = row2.Height();

        min1 = row1.MinHeight();
        max1 = row1.MaxHeight();
        min2 = row2.MinHeight();
        max2 = row2.MaxHeight();
    }

    const double minDelta1 = min1 - data.definition1OriginalActualLength;
    const double maxDelta1 = std::isfinite(max1)
        ? (max1 - data.definition1OriginalActualLength)
        : std::numeric_limits<double>::infinity();

    const double minDelta2 = std::isfinite(max2)
        ? (data.definition2OriginalActualLength - max2)
        : -std::numeric_limits<double>::infinity();
    const double maxDelta2 = data.definition2OriginalActualLength - min2;

    data.minDelta = std::max(minDelta1, minDelta2);
    data.maxDelta = std::min(maxDelta1, maxDelta2);
    data.lastAppliedDelta = 0.0;

    return true;
}

bool GridSplitter::ApplyResizeDelta(ResizeData& data, double delta)
{
    if (!data.parentGrid)
    {
        return false;
    }

    const double clampedDelta = ClampDouble(delta, data.minDelta, data.maxDelta);
    if (std::abs(clampedDelta - data.lastAppliedDelta) < 1e-6)
    {
        return false;
    }

    const double newActual1 = std::max(0.0, data.definition1OriginalActualLength + clampedDelta);
    const double newActual2 = std::max(0.0, data.definition2OriginalActualLength - clampedDelta);

    const bool isStar1 = data.definition1OriginalLength.GridUnitType == winrt::GridUnitType::Star;
    const bool isStar2 = data.definition2OriginalLength.GridUnitType == winrt::GridUnitType::Star;

    winrt::GridLength newLength1{};
    winrt::GridLength newLength2{};

    if (isStar1 && isStar2)
    {
        const double totalActual = data.definition1OriginalActualLength + data.definition2OriginalActualLength;
        const double totalStars = data.definition1OriginalLength.Value + data.definition2OriginalLength.Value;

        if (totalActual > 0.0 && totalStars > 0.0)
        {
            const double star1 = (newActual1 / totalActual) * totalStars;
            const double star2 = std::max(0.0, totalStars - star1);
            newLength1 = { star1, winrt::GridUnitType::Star };
            newLength2 = { star2, winrt::GridUnitType::Star };
        }
        else
        {
            newLength1 = { newActual1, winrt::GridUnitType::Pixel };
            newLength2 = { newActual2, winrt::GridUnitType::Pixel };
        }
    }
    else if (isStar1)
    {
        newLength1 = data.definition1OriginalLength;
        newLength2 = { newActual2, winrt::GridUnitType::Pixel };
    }
    else if (isStar2)
    {
        newLength1 = { newActual1, winrt::GridUnitType::Pixel };
        newLength2 = data.definition2OriginalLength;
    }
    else
    {
        newLength1 = { newActual1, winrt::GridUnitType::Pixel };
        newLength2 = { newActual2, winrt::GridUnitType::Pixel };
    }

    if (data.direction == winrt::GridResizeDirection::Columns)
    {
        auto const columns = data.parentGrid.ColumnDefinitions();
        if (data.definition1Index < columns.Size() && data.definition2Index < columns.Size())
        {
            columns.GetAt(data.definition1Index).Width(newLength1);
            columns.GetAt(data.definition2Index).Width(newLength2);
        }
    }
    else
    {
        auto const rows = data.parentGrid.RowDefinitions();
        if (data.definition1Index < rows.Size() && data.definition2Index < rows.Size())
        {
            rows.GetAt(data.definition1Index).Height(newLength1);
            rows.GetAt(data.definition2Index).Height(newLength2);
        }
    }

    data.lastAppliedDelta = clampedDelta;
    return true;
}

bool GridSplitter::ApplyKeyboardResize(double delta)
{
    ResizeData data{};
    if (!TryInitializeResizeData(data))
    {
        return false;
    }

    return ApplyResizeDelta(data, delta);
}

void GridSplitter::UpdateVisualState()
{
    auto const state =
        !IsEnabled() ? L"Disabled" :
        m_isDragging ? L"Pressed" :
        m_isPointerOver ? L"PointerOver" : L"Normal";

    winrt::VisualStateManager::GoToState(*this, state, true /* useTransitions */);
}

void GridSplitter::UpdateOrientationVisualState()
{
    const bool isColumns = ResolveResizeDirection() == winrt::GridResizeDirection::Columns;
    winrt::VisualStateManager::GoToState(*this, isColumns ? L"Vertical" : L"Horizontal", true /* useTransitions */);
}

void GridSplitter::UpdateResizeCursor()
{
    if (!m_templateApplied)
    {
        return;
    }

    if (!IsEnabled())
    {
        if (ProtectedCursor())
        {
            ProtectedCursor(nullptr);
        }
        return;
    }

    const auto shape = ResolveResizeDirection() == winrt::GridResizeDirection::Columns
        ? winrt::InputSystemCursorShape::SizeWestEast
        : winrt::InputSystemCursorShape::SizeNorthSouth;

    if (auto const current = ProtectedCursor().try_as<winrt::InputSystemCursor>();
        current && current.CursorShape() == shape)
    {
        return;
    }

    ProtectedCursor(winrt::InputSystemCursor::Create(shape).as<winrt::InputCursor>());
}

void GridSplitter::UpdateManipulationMode()
{
    const bool isColumns = ResolveResizeDirection() == winrt::GridResizeDirection::Columns;
    ManipulationMode(isColumns
        ? winrt::ManipulationModes::TranslateX
        : winrt::ManipulationModes::TranslateY);
}

double GridSplitter::EffectiveDragIncrement()
{
    const double value = DragIncrement();
    return (std::isfinite(value) && value > 0.0) ? value : c_defaultDragIncrement;
}

double GridSplitter::EffectiveKeyboardIncrement()
{
    const double value = KeyboardIncrement();
    return (std::isfinite(value) && value > 0.0) ? value : c_defaultKeyboardIncrement;
}

void GridSplitter::EndDrag()
{
    m_isDragging = false;
    m_hasActiveResizeData = false;
    m_resizeData = {};
    UpdateVisualState();
}

void GridSplitter::ReleaseCapturedPointer() noexcept
{
    if (m_capturedPointer)
    {
        ReleasePointerCapture(m_capturedPointer);
        m_capturedPointer = nullptr;
        m_capturedPointerId = 0;
    }
}
