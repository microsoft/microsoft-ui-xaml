// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "CppWinRTHelpers.h"
#include "ColorConversion.h"

enum class IncrementDirection
{
    Lower,
    Higher,
};

enum class IncrementAmount
{
    Small,
    Large,
};

Hsv IncrementColorChannel(
    const Hsv &originalHsv,
    winrt::ColorPickerHsvChannel channel,
    IncrementDirection direction,
    IncrementAmount amount,
    bool shouldWrap,
    double minBound,
    double maxBound);

template <typename T>
int sgn(T val);

Hsv FindNextNamedColor(
    const Hsv& originalHsv,
    winrt::ColorPickerHsvChannel channel,
    IncrementDirection direction,
    bool shouldWrap,
    double minBound,
    double maxBound);

double IncrementAlphaChannel(
    double originalAlpha,
    IncrementDirection direction,
    IncrementAmount amount,
    bool shouldWrap,
    double minBound,
    double maxBound);

// Returns the index of the entry for a position (in DIPs) in a row-major map of round(imageWidth) * round(imageHeight)
// HSV values. Positions outside the image are moved to its closest edge. Returns nullopt if the map is too small.
std::optional<size_t> GetHsvValueIndexAtPosition(
    double x,
    double y,
    double imageWidth,
    double imageHeight,
    size_t hsvValueCount);

void CreateCheckeredBackgroundAsync(
    int width,
    int height,
    winrt::Color checkerColor,
    std::shared_ptr<std::vector<byte>> const& bgraCheckeredPixelData,
    winrt::IAsyncAction &asyncActionToAssign,
    winrt::DispatcherQueue &dispatcherQueue,
    std::function<void(winrt::WriteableBitmap)> completedFunction);

winrt::WriteableBitmap CreateBitmapFromPixelData(
    int pixelWidth,
    int pixelHeight,
    std::shared_ptr<std::vector<byte>> const& bgraPixelData);

winrt::LoadedImageSurface CreateSurfaceFromPixelData(
    int pixelWidth,
    int pixelHeight,
    std::shared_ptr<std::vector<byte>> const& bgraPixelData);

void CancelAsyncAction(winrt::IAsyncAction const& action);