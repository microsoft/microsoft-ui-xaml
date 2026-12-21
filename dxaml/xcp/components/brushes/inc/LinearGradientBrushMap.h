// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <functional>
#include <unordered_map>
#include <fwd/windows.ui.composition.h>

// A Xaml LinearGradientBrush may need to create multiple WUC CompositionLinearGradientBrushes if absolute mapping modes or
// relative transforms are involved. Each WUC brush corresponds to a different sized element using the brush. This class sorts
// out the mapping between a size and a brush.
//
// The visuals that use these WUC brushes keep them alive, so this is only a cache that lets elements with the same size share
// a brush. Elements request their brush only when they're re-rendered, so the cache can't tell which brushes are still shown.
// It keeps every size until it holds more than a few, which covers most brushes, such as the default control border brushes.
// Beyond that, it drops the sizes that weren't requested in the current or the previous frame. Otherwise an element that keeps
// changing size (e.g. while its window is resized) would keep a WUC brush, with all of its gradient stops, alive for every
// size it ever had.
class LinearGradientBrushMap
{
public:
    wrl::ComPtr<WUComp::ICompositionBrush> GetBrush(
        _In_ const XRECTF& brushBounds,
        _In_ WUComp::ICompositor4* compositor,
        XUINT32 frameNumber);

    void ReleaseDCompResources();

private:
    struct SizeHash
    {
        size_t operator()(const XSIZEF& size) const
        {
            return std::hash<float>()(size.width) ^ (std::hash<float>()(size.height) << 1);
        }
    };

    struct Entry
    {
        wrl::ComPtr<WUComp::ICompositionBrush> brush;
        XUINT32 lastUsedFrame;
    };

    // Number of sizes the map keeps before it starts dropping sizes that aren't in use.
    static constexpr size_t c_sizesKeptWithoutCleanup = 16;

    std::unordered_map<XSIZEF, Entry, SizeHash> m_entries;
    XUINT32 m_lastCleanupFrame = 0;
};