// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ColorHelpers.h"
#include "ColorSpectrumTestHooks.h"

int ColorSpectrumTestHooks::GetHsvValueIndexAtPosition(double x, double y, double imageWidth, double imageHeight, int hsvValueCount)
{
    const auto index = ::GetHsvValueIndexAtPosition(x, y, imageWidth, imageHeight, static_cast<size_t>(hsvValueCount));
    return index ? static_cast<int>(*index) : -1;
}
