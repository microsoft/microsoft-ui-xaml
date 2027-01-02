// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TableViewCellsPanel.h"
#include "TableViewColumn.h"
#include "TableViewRow.h"
#include "TableView.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace
{
    // A change of more than this (device-independent px) in a cell's own measured width between passes
    // triggers a deferred column-width re-resolve, so an Auto column re-sizes (grows OR shrinks) when a
    // *realized* cell's content changes during interaction (slider/expander/edit). The threshold
    // absorbs sub-pixel / layout-rounding noise so steady state doesn't churn.
    constexpr double c_columnMeasureChangeThreshold = 0.5;
}

winrt::TableViewColumn TableViewCellsPanel::ColumnForCell(winrt::UIElement const& child)
{
    if (auto const fe = child.try_as<winrt::FrameworkElement>())
    {
        return fe.Tag().try_as<winrt::TableViewColumn>();
    }
    return nullptr;
}

winrt::FrameworkElement TableViewCellsPanel::CellForColumn(const winrt::Panel& host, winrt::TableViewColumn const& column)
{
    if (!host || !column)
    {
        return nullptr;
    }

    auto const children = host.Children();
    const uint32_t count = children.Size();
    for (uint32_t i = 0; i < count; ++i)
    {
        if (auto const cell = children.GetAt(i).try_as<winrt::FrameworkElement>())
        {
            if (cell.Tag().try_as<winrt::TableViewColumn>() == column)
            {
                return cell;
            }
        }
    }
    return nullptr;
}

double TableViewCellsPanel::MeasuredWidthForColumn(winrt::TableViewColumn const& column) const
{
    if (!column)
    {
        return 0.0;
    }

    // Non-owning identity key (see m_measuredWidthsByColumn note) -- a raw pointer instead of a
    // per-lookup weak_ref resolve on the hot layout path; O(1) hash lookup.
    void* const key = winrt::get_self<TableViewColumn>(column);
    auto const it = m_measuredWidthsByColumn.find(key);
    return it != m_measuredWidthsByColumn.end() ? it->second : 0.0;
}

void TableViewCellsPanel::CacheMeasuredWidthForColumn(winrt::TableViewColumn const& column, double measuredWidth)
{
    if (!column)
    {
        return;
    }

    measuredWidth = std::max(0.0, measuredWidth);
    void* const key = winrt::get_self<TableViewColumn>(column);
    // Grow-only within the pass (the map is cleared each MeasureOverride); operator[] default-inserts
    // 0.0 on first sight of the column this pass, so max() yields the measured width.
    auto& cachedWidth = m_measuredWidthsByColumn[key];
    cachedWidth = std::max(cachedWidth, measuredWidth);
}

bool TableViewCellsPanel::RecordAndDetectMeasuredWidthChange(
    winrt::TableViewColumn const& column, double measuredWidth,
    std::unordered_map<void*, double>& newLastMeasured) const
{
    void* const key = winrt::get_self<TableViewColumn>(column);

    auto const it = m_lastMeasuredWidthsByColumn.find(key);
    const bool hadPrevious = it != m_lastMeasuredWidthsByColumn.end();
    const double previous = hadPrevious ? it->second : 0.0;

    // Record for next pass regardless (the caller swaps newLastMeasured into the member after the loop).
    newLastMeasured[key] = measuredWidth;

    // First time this panel sees the column: no history, so no change signal (a fresh/realized row's
    // initial sizing is already driven by ElementPrepared -> InvalidateMeasure).
    return hadPrevious && std::abs(measuredWidth - previous) > c_columnMeasureChangeThreshold;
}

void TableViewCellsPanel::InvalidateMeasuredWidths()
{
    m_measuredWidthsByColumn.clear();
    m_lastMeasuredWidthsByColumn.clear();
    InvalidateMeasure();
}

winrt::Size TableViewCellsPanel::MeasureOverride(winrt::Size const& availableSize)
{
    TableView::ElementLayoutScope const layoutScope;
    const float infinity = std::numeric_limits<float>::infinity();
    float width = 0.0f;
    float height = 0.0f;

    m_measuredWidthsByColumn.clear();

    // Rebuilt below from only the columns measured this pass, then swapped into
    // m_lastMeasuredWidthsByColumn -- so removed/collapsed columns are pruned automatically.
    std::unordered_map<void*, double> newLastMeasured;
    newLastMeasured.reserve(m_lastMeasuredWidthsByColumn.size());

    // If a realized Auto cell's own measured width changed since the last pass (grow or shrink), the
    // column may need to re-resolve. Remember the owning TableView and request a deferred re-resolve
    // after the loop -- the body ScrollViewer otherwise absorbs the cell's measure invalidation, so
    // TableView::MeasureOverride (and ResolveColumnWidths) would never re-run for live content changes.
    winrt::TableView ownerNeedingResolve{ nullptr };

    for (winrt::UIElement const& child : Children())
    {
        auto const column = ColumnForCell(child);

        // Cells with no owning column (defensive): measure unconstrained and take their natural width.
        if (!column)
        {
            child.Measure({ infinity, availableSize.Height });
            const auto childDesired = child.DesiredSize();
            height = std::max(height, childDesired.Height);
            width += childDesired.Width;
            continue;
        }

        // Collapsed columns occupy no width; still measure once (at zero width) so the child has a
        // valid measure, consistent with being arranged at zero width.
        if (column.Visibility() != winrt::Visibility::Visible)
        {
            child.Measure({ 0.0f, availableSize.Height });
            continue;
        }

        const float columnWidth = static_cast<float>(std::max(0.0, column.ActualWidth()));

        if (column.Width().GridUnitType == winrt::GridUnitType::Auto)
        {
            // Only Auto columns depend on content width. Measure unconstrained to discover the cell's
            // natural width and cache it; TableView pulls the max across header + realized rows once per
            // pass to resolve the Auto column width.
            child.Measure({ infinity, availableSize.Height });
            const auto childDesired = child.DesiredSize();
            height = std::max(height, childDesired.Height);
            CacheMeasuredWidthForColumn(column, childDesired.Width);

            // Change signal: this cell's own measured width differs from the previous pass (grow OR
            // shrink). Comparing to the cell's own history -- not the column width -- is convergent: a
            // stably-narrower cell reports the same width each pass (no signal), while a cell whose
            // content actually changed reports a delta and asks the owner to re-resolve. Once the
            // re-resolve settles the column and the cell re-measures unchanged, the delta is zero and it
            // stops firing (MaxWidth-clamped columns also converge, since the compare is history-based,
            // not against the clamped column width -- so no ping-pong).
            if (RecordAndDetectMeasuredWidthChange(column, childDesired.Width, newLastMeasured) &&
                !ownerNeedingResolve)
            {
                ownerNeedingResolve = winrt::get_self<TableViewColumn>(column)->GetOwningTableView();
            }

            // Re-measure at the resolved width ONLY when the column is narrower than the content (e.g.
            // clamped by MaxWidth). XAML's arrange would otherwise expand the cell's render size to its
            // desired width and clip it to the column slot -- clipping away the cell's right border (the
            // vertical gridline); the constrained measure keeps ellipsized content and the border within
            // the column, and lets width-sensitive content report the height it wants at the column
            // width. When the column is at least as wide as the content, the unconstrained measure
            // already fits (no clip, no wrap, stable height), so the second measure is skipped -- this
            // mirrors CGrid, which measures unclamped Auto cells only once and does not re-measure them.
            if (columnWidth > 0.0f && columnWidth < childDesired.Width)
            {
                child.Measure({ columnWidth, availableSize.Height });
                height = std::max(height, child.DesiredSize().Height);
            }

            width += columnWidth;
        }
        else
        {
            // Pixel / Star: the width is independent of content, so skip the unconstrained probe and
            // measure once directly at the resolved column width (CGrid measures Star cells once, after
            // star resolution, at the resolved width; Pixel cells once at the fixed width). Before the
            // width is resolved (first pass, ActualWidth == 0), fall back to an unconstrained measure for
            // a provisional height; the panel is re-measured after ResolveColumnWidths sets ActualWidth.
            child.Measure({ columnWidth > 0.0f ? columnWidth : infinity, availableSize.Height });
            height = std::max(height, child.DesiredSize().Height);
            width += columnWidth;
        }
    }

    // Adopt this pass's measured widths as the baseline for the next pass (prunes removed/collapsed
    // columns since only columns measured above were recorded).
    m_lastMeasuredWidthsByColumn = std::move(newLastMeasured);

    // Deferred (not during this measure) so it runs after the current layout pass; TableView debounces
    // so repeated change signals collapse to a single re-resolve.
    if (ownerNeedingResolve)
    {
        winrt::get_self<TableView>(ownerNeedingResolve)->RequestColumnWidthResolve();
    }

    return { width, height };
}

winrt::Size TableViewCellsPanel::ArrangeOverride(winrt::Size const& finalSize)
{
    TableView::ElementLayoutScope const layoutScope;
    size_t index = 0;
    float x = 0.0f;

    for (winrt::UIElement const& child : Children())
    {
        auto const column = ColumnForCell(child);
        const float w = column
            ? (column.Visibility() == winrt::Visibility::Visible ? static_cast<float>(std::max(0.0, column.ActualWidth())) : 0.0f)
            : child.DesiredSize().Width;

        // Cells are arranged at the resolved column width; content wider than the column clips/ellipsizes.
        child.Arrange({ x, 0.0f, w, finalSize.Height });
        x += w;

        // A new cell gets its height only here, and so does a cell whose row grew or shrank.
        if (auto const clip = index < m_frozenOverlapClips.size() ? m_frozenOverlapClips[index].get() : nullptr)
        {
            auto rect = clip.Rect();
            const float height = child.RenderSize().Height;
            if (rect.Height != height)
            {
                const bool isFirstArrange = rect.Height <= 0.0f;
                rect.Height = height;
                clip.Rect(rect);
                if (isFirstArrange && !child.Clip())
                {
                    child.Clip(clip);
                }
            }
        }
        ++index;
    }

    return { x, finalSize.Height };
}

void TableViewCellsPanel::ApplyFrozenColumnLayout(const winrt::Panel& host, double horizontalOffset, double leadingFrozenWidth)
{
    if (!host)
    {
        return;
    }

    // The pin math below runs entirely in logical (pre-mirror) LTR coordinates: children arrange
    // left-to-right regardless of FlowDirection, and XAML applies RTL as a single mirror transform
    // at the FlowDirection boundary above this panel. That mirror flips the counter-translation and
    // the clip geometry uniformly, so a Leading-frozen prefix pinned at logical-left lands on the
    // visual right under RTL - exactly where FrozenEdge.Leading must pin. No RTL special-casing is
    // needed here; the same code pins the correct edge in both flow directions.

    auto const cellsPanel = host.try_as<winrt::TableViewCellsPanel>();
    auto* const cellsPanelImpl = cellsPanel ? winrt::get_self<TableViewCellsPanel>(cellsPanel) : nullptr;
    if (cellsPanelImpl)
    {
        cellsPanelImpl->m_frozenOverlapClips.clear();
    }

    // Accumulate each cell's panel-space left edge from column ActualWidth.
    double panelX = 0.0;
    // Only the contiguous leading prefix (from the first cell) is pinned. A Leading flag on a
    // non-prefix column is treated as non-frozen so it cannot overlap scrolled cells.
    bool inLeadingPrefix = true;
    auto children = host.Children();
    const uint32_t count = children.Size();
    for (uint32_t i = 0; i < count; ++i)
    {
        auto element = children.GetAt(i).try_as<winrt::FrameworkElement>();
        if (!element)
        {
            continue;
        }

        auto column = element.Tag().try_as<winrt::TableViewColumn>();
        const double cellWidth = column
            ? (column.Visibility() == winrt::Visibility::Visible ? std::max(0.0, column.ActualWidth()) : 0.0)
            : std::max(0.0, element.ActualWidth());
        const bool columnIsLeading = column && column.FrozenEdge() == winrt::TableViewFrozenEdge::Leading;
        const bool isLeadingFrozen = inLeadingPrefix && columnIsLeading;
        if (column && !columnIsLeading)
        {
            // First non-Leading column ends the frozen prefix; later Leading columns are not pinned.
            inLeadingPrefix = false;
        }

        if (isLeadingFrozen)
        {
            // Counter-translate by the scroll offset and paint above scrolled cells.
            // Translation X/Y has no visual effect unless enabled on the element first.
            winrt::ElementCompositionPreview::SetIsTranslationEnabled(element, true);
            element.Translation({ static_cast<float>(horizontalOffset), 0.0f, 0.0f });
            winrt::Canvas::SetZIndex(element, c_frozenZIndex);
            element.Clip(nullptr);
        }
        else
        {
            element.Translation({ 0.0f, 0.0f, 0.0f });
            winrt::Canvas::SetZIndex(element, 0);

            // Hide local x below leadingFrozenWidth - panelX + offset.
            const double clipLeft = (leadingFrozenWidth > 0.0)
                ? std::max(0.0, leadingFrozenWidth + horizontalOffset - panelX)
                : 0.0;
            if (clipLeft > 0.0 && cellWidth > 0.0)
            {
                // A zero-width clip hides cells fully covered by the pinned region.
                const double clipWidth = std::max(0.0, cellWidth - clipLeft);
                const float clipHeight = static_cast<float>(element.ActualHeight());
                auto geometry = element.Clip().try_as<winrt::RectangleGeometry>();
                if (!geometry || clipHeight <= 0.0f)
                {
                    // Skip clipping until arranged instead of using a magic tall sentinel: a clip without a height
                    // would hide the whole cell, and a host that arranges on its own would leave it that way.
                    geometry = winrt::RectangleGeometry();
                    element.Clip(clipHeight > 0.0f ? geometry : nullptr);
                }
                geometry.Rect(winrt::Rect{
                    static_cast<float>(clipLeft),
                    0.0f,
                    static_cast<float>(clipWidth),
                    clipHeight });
                if (cellsPanelImpl)
                {
                    auto& frozenOverlapClips = cellsPanelImpl->m_frozenOverlapClips;
                    while (frozenOverlapClips.size() < i)
                    {
                        frozenOverlapClips.emplace_back(cellsPanelImpl);
                    }
                    frozenOverlapClips.emplace_back(cellsPanelImpl, geometry);
                }
            }
            else
            {
                element.Clip(nullptr);
            }
        }

        panelX += cellWidth;
    }
}
