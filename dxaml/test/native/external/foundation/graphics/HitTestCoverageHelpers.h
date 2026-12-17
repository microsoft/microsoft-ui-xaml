// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "GraphicsCoverageTestHelpers.h"
#include <cmath>
#include <string>
#include <vector>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

// Whether element is among the elements of subtree at the point, given in element coordinates. UI thread.
inline bool IsPointHit(xaml::UIElement^ subtree, xaml::UIElement^ element, float x, float y)
{
    const wf::Point hostPoint = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
    return ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(hostPoint, subtree), element);
}

// Whether element is among the elements of subtree touched by the square with the given top left corner (in element
// coordinates) and side. UI thread.
inline bool IsRectHit(xaml::UIElement^ subtree, xaml::UIElement^ element, float x, float y, float size)
{
    const wf::Point hostPoint = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
    return ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(wf::Rect(hostPoint.X, hostPoint.Y, size, size), subtree), element);
}

// Counts the checks of a test and records the failed ones, which are logged and verified at the end, so that one run
// reports every wrong point and the UI thread block does not abort at the first one.
struct HitChecker
{
    int checks = 0;
    std::vector<std::wstring> failures;

    void Expect(bool actual, bool expected, const std::wstring& what)
    {
        ++checks;
        if (actual != expected)
        {
            failures.push_back(what + (expected ? L": expected a hit" : L": expected a miss"));
        }
    }

    void Verify(int minimumChecks)
    {
        LOG_OUTPUT(L"%d checks, %d failures", checks, static_cast<int>(failures.size()));
        for (const auto& failure : failures)
        {
            LOG_OUTPUT(L"FAILED %s", failure.c_str());
        }
        VERIFY_ARE_EQUAL(0, static_cast<int>(failures.size()));
        VERIFY_IS_TRUE(checks >= minimumChecks);
    }
};

inline std::wstring DescribePoint(const wchar_t* name, double x, double y)
{
    return std::wstring(name) + L" at (" + std::to_wstring(static_cast<int>(std::lround(x * 10))) + L"/10, " + std::to_wstring(static_cast<int>(std::lround(y * 10))) + L"/10)";
}

} } } } } }
