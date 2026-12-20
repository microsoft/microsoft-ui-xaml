// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <functional>
#include <unordered_map>
#include <fwd/windows.ui.composition.h>

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Brushes { class LinearGradientBrushMapUnitTests; } } } } } }

// A Xaml LinearGradientBrush may need to create multiple WUC CompositionLinearGradientBrushes if absolute mapping modes or
// relative transforms are involved. Each WUC brush corresponds to a different sized element using the brush. This class sorts
// out the mapping between a size and a brush.
//
// The visuals that use these WUC brushes keep them alive, so this is only a cache that lets elements with the same size share
// a brush. Once per frame, when a new size is requested, the cache drops the brushes that no visual uses anymore. Otherwise an
// element that keeps changing size (e.g. while its window is resized) would keep a WUC brush, with all of its gradient stops,
// alive for every size it ever had. Brushes that are still in use stay cached, so elements that aren't re-rendered keep
// sharing their brush with new elements of the same size.
class LinearGradientBrushMap
{
    friend class ::Windows::UI::Xaml::Tests::Foundation::Brushes::LinearGradientBrushMapUnitTests;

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

    void ReleaseUnusedBrushes();

    std::unordered_map<XSIZEF, wrl::ComPtr<WUComp::ICompositionBrush>, SizeHash> m_entries;
    XUINT32 m_lastReleaseFrame = 0;
    bool m_hasReleased = false;
};