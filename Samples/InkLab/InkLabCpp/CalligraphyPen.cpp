// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#include "pch.h"
#include "CalligraphyPen.h"
#if __has_include("CalligraphyPen.g.cpp")
#include "CalligraphyPen.g.cpp"
#endif

namespace winrt::InkLabCpp::implementation
{
    Windows::UI::Input::Inking::InkDrawingAttributes CalligraphyPen::CreateInkDrawingAttributesCore(
        Microsoft::UI::Xaml::Media::Brush const& brush, double strokeWidth)
    {
        m_createCount++;
        Windows::UI::Input::Inking::InkDrawingAttributes attributes;
        attributes.PenTip(Windows::UI::Input::Inking::PenTipShape::Rectangle);
        attributes.Size({ static_cast<float>(strokeWidth), static_cast<float>(strokeWidth * 2) });
        attributes.IgnorePressure(true);
        attributes.FitToCurve(false);
        attributes.PenTipTransform(Windows::Foundation::Numerics::make_float3x2_rotation(3.14159265f / 4));
        if (auto solid = brush.try_as<Microsoft::UI::Xaml::Media::SolidColorBrush>())
        {
            attributes.Color(solid.Color());
        }
        return attributes;
    }
}
