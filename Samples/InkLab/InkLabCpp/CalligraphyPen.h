// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#pragma once

#include "CalligraphyPen.g.h"

namespace winrt::InkLabCpp::implementation
{
    struct CalligraphyPen : CalligraphyPenT<CalligraphyPen>
    {
        CalligraphyPen() = default;

        int32_t CreateCount() const { return m_createCount; }

        Windows::UI::Input::Inking::InkDrawingAttributes CreateInkDrawingAttributesCore(
            Microsoft::UI::Xaml::Media::Brush const& brush, double strokeWidth);

    private:
        int32_t m_createCount{ 0 };
    };
}

namespace winrt::InkLabCpp::factory_implementation
{
    struct CalligraphyPen : CalligraphyPenT<CalligraphyPen, implementation::CalligraphyPen>
    {
    };
}
