// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ColorSpectrumTestHooks.g.h"

class ColorSpectrumTestHooks :
    public winrt::implementation::ColorSpectrumTestHooksT<ColorSpectrumTestHooks>
{
public:
    static int GetHsvValueIndexAtPosition(double x, double y, double imageWidth, double imageHeight, int hsvValueCount);
};
