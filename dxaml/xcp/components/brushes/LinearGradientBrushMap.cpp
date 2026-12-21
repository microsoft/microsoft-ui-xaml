// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include <RenderingResourceDiagnostics.h>
#include <XamlProfilerTracing.h>
#include "LinearGradientBrushMap.h"

#include <microsoft.ui.composition.h>

wrl::ComPtr<WUComp::ICompositionBrush> LinearGradientBrushMap::GetBrush(
    _In_ const XRECTF& brushBounds,
    _In_ WUComp::ICompositor4* compositor,
    XUINT32 frameNumber)
{
    XSIZEF elementSize = { brushBounds.Width, brushBounds.Height };

    auto entry = m_entries.find(elementSize);

    if (entry == m_entries.end())
    {
        // Once the map holds more than a few sizes, drop the ones that weren't requested in this frame or the previous one,
        // at most once per frame. Dropping only releases the map's reference: a brush that's still shown stays alive on its
        // visuals, and a later element of that size gets a new brush instead of sharing it.
        if (m_entries.size() > c_sizesKeptWithoutCleanup && frameNumber != m_lastCleanupFrame)
        {
            for (auto it = m_entries.begin(); it != m_entries.end();)
            {
                it = (frameNumber - it->second.lastUsedFrame > 1) ? m_entries.erase(it) : std::next(it);
            }
            m_lastCleanupFrame = frameNumber;
        }

        wrl::ComPtr<WUComp::ICompositionLinearGradientBrush> linearGradientBrush;
        IFCFAILFAST(compositor->CreateLinearGradientBrush(linearGradientBrush.ReleaseAndGetAddressOf()));
        if (XamlProfilerTracing::IsProfilerEnabled())
        {
            RenderingResourceDiagnostics::LogResourceCreated(RenderingResourceDiagnostics::ResourceKind::LinearGradientBrush);
        }

        wrl::ComPtr<WUComp::ICompositionBrush> gradientAsCBrush;
        IFCFAILFAST(linearGradientBrush.As(&gradientAsCBrush));
        entry = m_entries.emplace(elementSize, Entry{ std::move(gradientAsCBrush), frameNumber }).first;
    }

    entry->second.lastUsedFrame = frameNumber;
    return entry->second.brush;
}

void LinearGradientBrushMap::ReleaseDCompResources()
{
    m_entries.clear();
}