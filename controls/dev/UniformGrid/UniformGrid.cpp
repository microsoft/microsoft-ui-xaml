// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include <cmath>
#include "UniformGrid.h"

#include "UniformGrid.properties.cpp"

void UniformGrid::OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    const winrt::IDependencyProperty dependencyProperty = args.Property();

    if (dependencyProperty == s_RowsProperty ||
        dependencyProperty == s_ColumnsProperty ||
        dependencyProperty == s_FirstColumnProperty)
    {
        InvalidateMeasure();
        InvalidateArrange();
    }
}

void UniformGrid::UpdateComputedValues()
{
    m_columns = std::max(0, Columns());
    m_rows = std::max(0, Rows());
    m_firstColumn = std::max(0, FirstColumn());

    if (m_columns > 0 && m_firstColumn >= m_columns)
    {
        m_firstColumn = 0;
    }

    if (m_rows == 0 || m_columns == 0)
    {
        int nonCollapsedCount = 0;
        for (auto const& child : Children())
        {
            if (child.Visibility() != winrt::Visibility::Collapsed)
            {
                ++nonCollapsedCount;
            }
        }

        if (nonCollapsedCount == 0)
        {
            nonCollapsedCount = 1;
        }

        if (m_rows == 0)
        {
            if (m_columns > 0)
            {
                m_rows = (nonCollapsedCount + m_firstColumn + (m_columns - 1)) / m_columns;
            }
            else
            {
                m_rows = static_cast<int>(std::sqrt(static_cast<double>(nonCollapsedCount)));
                if ((m_rows * m_rows) < nonCollapsedCount)
                {
                    ++m_rows;
                }
                m_columns = m_rows;
            }
        }
        else if (m_columns == 0)
        {
            m_columns = (nonCollapsedCount + (m_rows - 1)) / m_rows;
        }
    }

    if (m_columns > 0 && m_firstColumn >= m_columns)
    {
        m_firstColumn = 0;
    }
}

winrt::Size UniformGrid::MeasureOverride(winrt::Size const& availableSize)
{
    UpdateComputedValues();

    const winrt::Size childConstraint{
        availableSize.Width / static_cast<float>(m_columns),
        availableSize.Height / static_cast<float>(m_rows)
    };

    float maxChildDesiredWidth = 0.0f;
    float maxChildDesiredHeight = 0.0f;

    for (auto const& child : Children())
    {
        child.Measure(childConstraint);
        const auto childDesiredSize = child.DesiredSize();

        if (maxChildDesiredWidth < childDesiredSize.Width)
        {
            maxChildDesiredWidth = childDesiredSize.Width;
        }

        if (maxChildDesiredHeight < childDesiredSize.Height)
        {
            maxChildDesiredHeight = childDesiredSize.Height;
        }
    }

    return winrt::Size{
        maxChildDesiredWidth * static_cast<float>(m_columns),
        maxChildDesiredHeight * static_cast<float>(m_rows)
    };
}

winrt::Size UniformGrid::ArrangeOverride(winrt::Size const& finalSize)
{
    if (m_columns == 0 || m_rows == 0)
    {
        UpdateComputedValues();
    }

    const float cellWidth = finalSize.Width / static_cast<float>(m_columns);
    const float cellHeight = finalSize.Height / static_cast<float>(m_rows);

    int col = m_firstColumn;
    int row = 0;

    for (auto const& child : Children())
    {
        const winrt::Rect childBounds{
            static_cast<float>(col) * cellWidth,
            static_cast<float>(row) * cellHeight,
            cellWidth,
            cellHeight
        };

        child.Arrange(childBounds);

        // Only advance to the next cell when the child is not collapsed.
        if (child.Visibility() != winrt::Visibility::Collapsed)
        {
            ++col;
            if (col >= m_columns)
            {
                col = 0;
                ++row;
            }
        }
    }

    return finalSize;
}
