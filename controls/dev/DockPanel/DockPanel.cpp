// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "DockPanel.h"

#include "DockPanel.properties.cpp"

void DockPanel::OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    const winrt::IDependencyProperty dependencyProperty = args.Property();

    if (dependencyProperty == s_LastChildFillProperty)
    {
        InvalidateMeasure();
        InvalidateArrange();
    }
}

void DockPanel::OnDockPropertyChanged(
    winrt::DependencyObject const& sender,
    winrt::DependencyPropertyChangedEventArgs const& /*args*/)
{
    if (auto const element = sender.try_as<winrt::UIElement>())
    {
        if (auto const parent = winrt::VisualTreeHelper::GetParent(element))
        {
            if (auto const dockPanel = parent.try_as<winrt::DockPanel>())
            {
                dockPanel.InvalidateMeasure();
                dockPanel.InvalidateArrange();
            }
        }
    }
}

winrt::Size DockPanel::MeasureOverride(winrt::Size const& availableSize)
{
    float parentWidth = 0.0f;
    float parentHeight = 0.0f;
    float accumulatedWidth = 0.0f;
    float accumulatedHeight = 0.0f;

    for (auto const& child : Children())
    {
        if (child.Visibility() == winrt::Visibility::Collapsed)
        {
            continue;
        }

        const winrt::Size childConstraint{
            std::max(0.0f, availableSize.Width - accumulatedWidth),
            std::max(0.0f, availableSize.Height - accumulatedHeight)
        };

        child.Measure(childConstraint);
        const winrt::Size childDesiredSize = child.DesiredSize();

        switch (GetDock(child))
        {
        case winrt::Dock::Left:
        case winrt::Dock::Right:
            parentHeight = std::max(parentHeight, accumulatedHeight + childDesiredSize.Height);
            accumulatedWidth += childDesiredSize.Width;
            break;

        case winrt::Dock::Top:
        case winrt::Dock::Bottom:
            parentWidth = std::max(parentWidth, accumulatedWidth + childDesiredSize.Width);
            accumulatedHeight += childDesiredSize.Height;
            break;
        }
    }

    parentWidth = std::max(parentWidth, accumulatedWidth);
    parentHeight = std::max(parentHeight, accumulatedHeight);

    return winrt::Size{ parentWidth, parentHeight };
}

winrt::Size DockPanel::ArrangeOverride(winrt::Size const& finalSize)
{
    const auto children = Children();
    const uint32_t totalChildrenCount = children.Size();
    const bool lastChildFill = LastChildFill();

    uint32_t nonFillChildrenCount = totalChildrenCount;
    if (lastChildFill)
    {
        for (uint32_t i = totalChildrenCount; i > 0; --i)
        {
            if (children.GetAt(i - 1).Visibility() != winrt::Visibility::Collapsed)
            {
                nonFillChildrenCount = i - 1;
                break;
            }
        }
    }

    float accumulatedLeft = 0.0f;
    float accumulatedTop = 0.0f;
    float accumulatedRight = 0.0f;
    float accumulatedBottom = 0.0f;

    for (uint32_t i = 0; i < totalChildrenCount; ++i)
    {
        auto const child = children.GetAt(i);
        if (child.Visibility() == winrt::Visibility::Collapsed)
        {
            continue;
        }

        const winrt::Size childDesiredSize = child.DesiredSize();
        winrt::Rect finalRect{
            accumulatedLeft,
            accumulatedTop,
            std::max(0.0f, finalSize.Width - (accumulatedLeft + accumulatedRight)),
            std::max(0.0f, finalSize.Height - (accumulatedTop + accumulatedBottom))
        };

        if (i < nonFillChildrenCount)
        {
            switch (GetDock(child))
            {
            case winrt::Dock::Left:
                accumulatedLeft += childDesiredSize.Width;
                finalRect.Width = childDesiredSize.Width;
                break;

            case winrt::Dock::Right:
                accumulatedRight += childDesiredSize.Width;
                finalRect.X = std::max(0.0f, finalSize.Width - accumulatedRight);
                finalRect.Width = childDesiredSize.Width;
                break;

            case winrt::Dock::Top:
                accumulatedTop += childDesiredSize.Height;
                finalRect.Height = childDesiredSize.Height;
                break;

            case winrt::Dock::Bottom:
                accumulatedBottom += childDesiredSize.Height;
                finalRect.Y = std::max(0.0f, finalSize.Height - accumulatedBottom);
                finalRect.Height = childDesiredSize.Height;
                break;
            }
        }

        child.Arrange(finalRect);
    }

    return finalSize;
}
